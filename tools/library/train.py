"""Render the original little train vignette. Requires rsvg-convert and FFmpeg."""
from math import cos, exp, pi, sin, tau
from pathlib import Path
from random import Random
import struct
import subprocess
import tempfile
import wave

SECONDS = 9
RATE = 16000
FPS = 20
SPEED = 160
INK = "#382744"
RED = "#ef4741"
CREAM = "#fff5dc"
PROJECT = Path(__file__).resolve().parents[2]

DEFS = """
<defs>
  <linearGradient id="sky" x1="0" y1="0" x2="0" y2="1">
    <stop stop-color="#55bde7"/><stop offset=".6" stop-color="#c3f2fc"/>
  </linearGradient>
  <linearGradient id="boiler" x1="0" y1="0" x2="0" y2="1">
    <stop stop-color="#ff6654"/><stop offset=".6" stop-color="#ee403f"/>
    <stop offset="1" stop-color="#bb2740"/>
  </linearGradient>
  <g id="cloud" fill="#fffbeb">
    <path d="M0 0C-23 0 -20 -27 5 -29C10 -66 61 -59 64 -31C83 -45 100 -27 98 -16C124 -20 123 0 103 0Z"/>
  </g>
  <g id="pine">
    <rect x="-5" y="-46" width="10" height="49" fill="#805250" rx="4"/>
    <path fill="#1c8f7e" d="M0 -133L-46 -24Q-48 -15 0 -15T46 -24Z"/>
    <path fill="#49b777" d="M0 -133L-35 -56Q0 -46 35 -56Z"/>
    <path fill="#7dcb65" d="M0 -133L-23 -83Q0 -74 23 -83Z"/>
  </g>
  <g id="tree">
    <circle cy="-81" r="50" fill="#4ba55d"/>
    <circle cy="-92" cx="-6" r="43" fill="#80c956"/>
    <path stroke="#796047" stroke-width="9" fill="none" d="M0 0V-75M0 -44L-22 -64"/>
    <circle cy="-101" cx="-24" r="6" fill="#ffd74a"/>
    <circle cy="-81" cx="26" r="7" fill="#ffe775"/>
  </g>
  <g id="mountain">
    <path d="M-154 116L-22 -36Q-3 -65 17 -43L179 116Z" fill="#70bbce"/>
    <path d="M-55 3L-22 -36Q-3 -65 17 -43L61 0L22 -8L1 6L-19 -7Z" fill="#ebf8f4"/>
  </g>
  <g id="flower">
    <path stroke="#348851" stroke-width="5" d="M0 0V40"/>
    <g fill="#fff5da"><circle cx="11" r="9"/><circle cx="-11" r="9"/>
    <circle cy="11" r="9"/><circle cy="-11" r="9"/></g>
    <circle r="7" fill="#ff9d26"/>
  </g>
  <g id="wheel">
    <circle r="36" fill="#282b52"/><circle r="28" fill="#ffba38"/>
    <circle r="22" fill="#cd4036"/>
    <path stroke="#ffcf4f" stroke-width="5" d="M-24 0H24M0 -24V24M-16 -16L16 16M16 -16L-16 16"/>
    <circle r="10" fill="#502e44"/><circle r="6" fill="#fffbe5"/>
  </g>
</defs>
"""


def use(name, x, y, scale=1, angle=0):
    return (f'<use xlink:href="#{name}" transform="translate({x:.2f} {y:.2f}) '
            f'scale({scale}) rotate({angle:.2f})"/>')


def landscape(t):
    sun = 516 - 4 * t
    out = ['<rect width="640" height="480" fill="url(#sky)"/>',
           f'<circle cx="{sun}" cy="79" r="49" fill="#ffe679"/>']
    for i in range(10):
        a = tau * i / 10 + t * .12
        x, y = sun + 62 * cos(a), 79 + 62 * sin(a)
        out.append(f'<circle cx="{x}" cy="{y}" r="5" fill="#ffef98"/>')
    for i in range(4):
        out.append(use("cloud", (i * 242 + 97 - t * 16) % 968 - 100, 72 + (i % 2) * 45, 0.85 + .19 * i))
    for i in range(5):
        out.append(use("mountain", (i * 229 - t * 9) % 1145 - 186, 170 + (i % 2) * 35, 1.2))
    for i in range(5):
        x = (i * 270 + 80 - t * 32) % 1350 - 300
        out.append(f'<ellipse cx="{x}" cy="336" rx="235" ry="{132 + (i % 2) * 49}" fill="#59b397"/>')
    out.append('<path fill="#a4d765" d="M0 246Q160 204 312 239T640 219V480H0Z"/>')
    for i in range(12):
        x = (i * 99 - t * 79) % 1188 - 105
        out.append(use(("pine", "pine", "tree", "pine")[i % 4], x, 286 - (i % 3) * 7, .65 + (i % 4) * .19))
    out.append('<path fill="#80c34d" d="M0 283Q317 328 640 262V480H0Z"/>')
    out.append('<path stroke="#93604f" stroke-width="18" d="M0 393H640"/>')
    for i in range(16):
        x = 47 * i - (t * SPEED) % 47
        out.append(f'<rect x="{x}" y="380" width="31" height="24" rx="4" fill="#5d4351"/>')
    out += ['<path stroke="#303457" stroke-width="11" d="M0 381H640"/>',
            '<path stroke="#dce4d9" stroke-width="4" d="M0 376H640"/>']
    return "".join(out)


def eyes(x, y, half, t):
    close = 1 if t % 2.73 < .14 else 6
    return "".join(f'<ellipse cx="{x+dx}" cy="{y}" rx="4.3" ry="{close}" fill="{INK}"/>'
                   for dx in (-half, half))


def passengers(t):
    paw = -15 + 31 * sin(8 * t)
    return f"""
    <g transform="translate(321 206)">
      <g fill="#9e5336" stroke="#ffc778" stroke-width="4">
        <circle cx="-34" cy="-27" r="15"/><circle cx="34" cy="-27" r="15"/>
      </g>
      <ellipse rx="47" ry="42" fill="#bc6938"/>
      <ellipse cy="13" rx="25" ry="17" fill="#ffe4a9"/>
      <ellipse cy="7" rx="8" ry="5" fill="{INK}"/>
      {eyes(3, -7, 18, t)}
      <path stroke="{INK}" stroke-width="3.5" fill="none" d="M-11 16Q-6 21 0 15Q7 22 13 15M0 15V9"/>
      <g fill="#ff9486"><ellipse cx="-30" cy="5" rx="8" ry="5"/><ellipse cx="30" cy="5" rx="8" ry="5"/></g>
      <g transform="translate(-42 41) rotate({paw})">
        <rect x="-15" y="-39" width="30" height="58" rx="15" fill="#d18047"/>
        <circle cy="-24" r="8" fill="#ffdaaa"/>
      </g>
    </g>
    <g transform="translate(151 {237 + 4*sin(6*t)})">
      <g fill="{CREAM}">
        <ellipse cx="-17" cy="-44" rx="11" ry="33" transform="rotate(-12)"/>
        <ellipse cx="13" cy="-43" rx="11" ry="35" transform="rotate(8)"/>
        <ellipse rx="41" ry="36"/>
      </g>
      <path stroke="#ffafaf" stroke-width="8" d="M-28 -59L-24 -39M21 -61L18 -43"/>
      {eyes(4, -7, 15, t + .86)}
      <path stroke="{INK}" fill="none" stroke-width="3" d="M-4 5Q3 14 12 5"/>
      <ellipse cx="-24" cy="2" rx="7" ry="5" fill="#ffafa3"/>
    </g>
    <g transform="translate(81 {225 + 4*cos(6*t)})">
      <circle r="33" fill="#ffe54f"/>
      <path stroke="#ffe54f" stroke-width="8" d="M0 -25L-4 -37L7 -29"/>
      {eyes(5, -6, 12, t + .32)}
      <ellipse cx="8" cy="6" rx="10" ry="6" fill="#f48325"/>
    </g>"""


def body(t):
    return f"""
    <g transform="translate(0 {1.8*sin(t*12)})">
      <path stroke="{INK}" stroke-width="13" d="M58 315H550"/>
      <rect x="254" y="119" width="135" height="196" rx="14" fill="#a22f3b"/>
      <rect x="254" y="112" width="135" height="194" rx="13" fill="#ffbc34"/>
      <rect x="263" y="144" width="116" height="116" rx="20" fill="#453759"/>
      {passengers(t)}
      <rect x="254" y="245" width="135" height="60" fill="#ffbf37" rx="7"/>
      <path d="M245 135Q251 107 275 107H364Q391 107 400 135Z" fill="{RED}"/>
      <path d="M245 135H400" stroke="#b83542" stroke-width="8"/>
      <rect x="495" y="151" width="45" height="75" rx="9" fill="#373566"/>
      <rect x="483" y="145" width="69" height="22" rx="8" fill="#ee3e39"/>
      <rect x="484" y="145" width="67" height="7" rx="3" fill="#ff8451"/>
      <rect x="420" y="184" width="39" height="54" rx="19" fill="#ffba32"/>
      <rect x="378" y="206" width="181" height="99" rx="16" fill="url(#boiler)"/>
      <path stroke="#ffb880" stroke-width="10" d="M400 222H514"/>
      <rect x="535" y="211" width="31" height="97" rx="14" fill="#33375d"/>
      <rect x="556" y="225" width="19" height="30" rx="9" fill="#ffec8d"/>
      <path stroke="#ffca43" stroke-width="10" d="M408 206V297M516 206V297"/>
      <rect x="237" y="292" width="348" height="25" rx="8" fill="#443359"/>
      <path fill="{RED}" d="M548 318H579L605 361H565Z"/>
      <rect x="31" y="250" width="178" height="68" rx="15" fill="#4856af"/>
      <path stroke="#648bee" stroke-width="38" d="M52 277H188"/>
      <rect x="20" y="244" width="199" height="17" rx="7" fill="{RED}"/>
      <path d="M36 295H203M269 277H353" stroke="#fff1b8" stroke-width="7"/>
    </g>"""


def engine(t):
    origin = -81 * exp(-1.4 * t) + 19 * sin(.82 * t)
    angle = t * SPEED / 36
    parts = [f'<g transform="translate({origin} 0)">']
    for i in range(7):
        age = (t + .41 * i) % 2.87
        r = 9 + age * 14
        parts.append(f'<circle cx="{518 - age*139}" cy="{136 - 139*(1-exp(-1.3*age))}" '
                     f'r="{r}" opacity="{.9 - .31*age}" fill="#fffce9"/>')
    parts.append(body(t))
    for x in [79, 165, 302, 401, 509]:
        parts.append(use("wheel", x, 341, 1, angle * 180 / pi))
    parts.append(f'<g transform="translate({16*cos(angle)} {341+16*sin(angle)})">')
    parts.append('<path d="M302 0H401" stroke="#ffe7bf" stroke-width="11"/>')
    for x in (302, 401):
        parts.append(f'<circle cx="{x}" r="7" fill="#fff2d5"/><circle cx="{x}" r="4" fill="#6b394b"/>')
    parts.append("</g></g>")
    return "".join(parts)


def scene(t):
    front = ['<path fill="#5cb35d" d="M0 417Q128 390 293 422T640 411V480H0Z"/>']
    for i in range(10):
        x = (i * 83 - t * 219) % 830 - 75
        front.append(use("flower", x, 425 + i * 13 % 49, .44 + (i % 3) * .21, 7 * cos(4 * t + i)))
    return ('<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
            'width="640" height="480" stroke-linecap="round" stroke-linejoin="round">' +
            DEFS + landscape(t) + engine(t) + "".join(front) + "</svg>")


def effects():
    """Broadband rail clicks and steam puffs, generated deterministically without musical tones."""
    noise = Random(137)
    samples = bytearray()
    slow = fast = 0.0
    for i in range(RATE * SECONDS):
        t = i / RATE
        random_sample = noise.uniform(-1, 1)
        slow += (random_sample - slow) * .09
        fast += (random_sample - fast) * .45
        crossing = t % (2 * 47 / SPEED)
        click = exp(-crossing * 67) + .69 * exp(-((crossing - .113) % .5875) * 79)
        hiss = t % .41
        puff = min(1, hiss * 25) * exp(-hiss * 13)
        level = min(1, t * 7, (SECONDS - t) * 7)
        sound = (16000 * slow * (.32 + click) + (fast - slow) * (3300 * puff + 7700 * click))
        samples.extend(struct.pack("<h", round(level * sound)))
    return bytes(samples)


def render(output):
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        wav = Path(folder) / "rails.wav"
        with wave.open(str(wav), "wb") as audio:
            audio.setparams((1, 2, RATE, 0, "NONE", "NONE"))
            audio.writeframes(effects())
        cmd = ["ffmpeg", "-v", "error", "-nostdin", "-y", "-f", "image2pipe", "-framerate", str(FPS),
               "-i", "pipe:0", "-i", str(wav), "-pix_fmt", "yuv420p", "-c:v", "libx264",
               "-crf", "16", "-c:a", "aac", "-b:a", "48k", "-movflags", "+faststart", str(output)]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE) as encoder:
            for frame in range(FPS * SECONDS):
                png = subprocess.run(["rsvg-convert"], input=scene(frame / FPS).encode(),
                                     stdout=subprocess.PIPE, check=True)
                encoder.stdin.write(png.stdout)
            encoder.stdin.close()
            if encoder.wait():
                raise RuntimeError("video encoding failed")


if __name__ == "__main__":
    render(PROJECT / "tools/library/fixtures/train.mp4")

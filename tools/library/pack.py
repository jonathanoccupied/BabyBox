"""Build the BabyBox media partition from local audio and video files."""
import argparse
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

MAGIC = 0x31424444
MAX_BYTES = 0x380000
MAX_TRACKS = 64
MAX_JPEG = 65536
FPS = 10
SAMPLE_RATE = 16000
PCM_FRAME = SAMPLE_RATE * 2 // FPS
HEADER = struct.Struct("<II")
ENTRY = struct.Struct("<IIII16s")
VIDEO = {".avi", ".mp4", ".mov", ".mkv", ".webm", ".m4v", ".mjpeg"}
AUDIO = {".wav", ".mp3", ".aac", ".m4a", ".flac", ".ogg", ".opus", ".aiff", ".aif", ".caf"}
FOLDERS = ("videos", "music", "voices", "prompts")
PROJECT = Path(__file__).resolve().parents[2]


def sources(media):
    prompts = set()
    for kind, folder in enumerate(FOLDERS, 1):
        directory = media / folder
        if not directory.exists():
            continue
        allowed = VIDEO if kind == 1 else AUDIO
        for path in sorted(directory.iterdir(), key=lambda p: p.name):
            if path.name.startswith(".") or path.suffix.lower() not in allowed:
                continue
            if not path.is_file() or not path.resolve().is_relative_to(media.resolve()):
                raise ValueError(f"invalid source: {path}")
            name = path.stem.encode("utf8")
            if kind == 4:
                if len(name) > 15 or name in prompts:
                    raise ValueError(f"prompt needs a unique name of 1–15 UTF-8 bytes: {path}")
                prompts.add(name)
            short_name = name[:15].decode("utf8", errors="ignore").encode("utf8")
            yield kind, path, short_name


def run(command):
    result = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, timeout=120)
    if result.returncode:
        raise ValueError(result.stderr[-640:].decode(errors="replace").strip() or "decode failed")
    return result.stdout


def decode(path, seconds, *output):
    return run(["ffmpeg", "-nostdin", "-v", "error", "-xerror", "-protocol_whitelist", "file,pipe",
                "-i", str(path.absolute()), "-t", str(seconds), *output])


def sound(path, seconds, *, optional=False):
    if optional:
        channels = run(["ffprobe", "-v", "error", "-protocol_whitelist", "file,pipe",
                        "-select_streams", "a:0", "-show_entries", "stream=index", "-of", "csv=p=0",
                        str(path.absolute())])
        if not channels.strip():
            return b""
    pcm = decode(path, seconds, "-map", "0:a:0", "-ac", "1", "-ar", str(SAMPLE_RATE),
                 "-af", "aresample=async=1:first_pts=0", "-f", "s16le", "pipe:1")
    if not pcm or len(pcm) % 2:
        raise ValueError("no complete PCM audio")
    return pcm


def video(path, seconds, quality, budget):
    frames = bytearray()
    vf = (f"fps={FPS},scale=320:240:force_original_aspect_ratio=decrease:force_divisible_by=2,"
          "pad=320:240:(ow-iw)/2:(oh-ih)/2,setsar=1")
    with tempfile.TemporaryDirectory() as folder:
        decode(path, seconds, "-map", "0:v:0", "-vf", vf, "-c:v", "mjpeg", "-q:v", str(quality),
               "-pix_fmt", "yuvj420p", "-threads", "1", str(Path(folder) / "%05d.jpg"))
        pcm = sound(path, seconds, optional=True)
        for i, file in enumerate(sorted(Path(folder).glob("*.jpg"))):
            jpeg = file.read_bytes()
            if not (jpeg.startswith(b"\xff\xd8") and b"\xff\xc0" in jpeg and jpeg.endswith(b"\xff\xd9")):
                raise ValueError(f"invalid baseline JPEG in frame {i}")
            if len(jpeg) > MAX_JPEG:
                raise ValueError(f"frame {i} exceeds 64 KiB, increase --quality number")
            frames.extend(struct.pack("<I", len(jpeg)))
            frames.extend(pcm[i * PCM_FRAME:(i + 1) * PCM_FRAME].ljust(PCM_FRAME, b"\0"))
            frames.extend(jpeg)
            if len(frames) > budget:
                raise ValueError("library full, shorten video or increase --quality number")
    if not frames:
        raise ValueError("video has no frames")
    return frames


def lab_audio(path, extra=None):
    data = path.read_bytes()
    if not data.startswith(b"LA01"):
        raise ValueError("invalid lab audio header")
    if extra is not None:
        lab_audio(path)  # The public pack must also work without the extension.
        if extra.is_symlink() or not extra.is_file() or extra.stat().st_size > 48006:
            raise ValueError("invalid optional voices")
        data = b"LA02" + data[4:] + extra.read_bytes()
    cursor = 4
    for _ in range(16 if extra is not None else 13):
        size = int.from_bytes(data[cursor:cursor + 2], "little")
        cursor += 2 + size
        if not 400 <= size <= 16000 or cursor > len(data):
            raise ValueError("invalid lab cue size")
    if cursor != len(data):
        raise ValueError("unexpected lab audio suffix")
    return data


def check_hints(data):
    return check_bank(data, b"LH01", 41, 410000)


def check_story(data):
    return check_bank(data, b"ST01", 13, 196000)


def check_bank(data, magic, count, budget):
    if not data.startswith(magic) or len(data) > budget:
        raise ValueError("invalid speech bank header or size")
    cursor = 4
    for index in range(count):
        size = int.from_bytes(data[cursor:cursor+2], "little")
        end = cursor + 2 + size
        if not 400 <= size <= 16000 or end+4 > len(data):
            raise ValueError(f"invalid speech clip length at {index}")
        if zlib.crc32(data[cursor:end]) != int.from_bytes(data[end:end+4], "little"):
            raise ValueError(f"invalid speech clip checksum at {index}")
        cursor = end + 4
    if cursor != len(data):
        raise ValueError("unexpected speech bank suffix")
    return data


def assemble(args):
    tracks = list(sources(args.media))
    reading = args.media / "reading.bin"
    if reading.is_file():
        tracks.append((6,reading,b"reading"))
    lab = args.media / "lab.bin"
    if lab.is_file():
        if not lab.resolve().is_relative_to(args.media.resolve()):
            raise ValueError("invalid lab audio path")
        tracks.append((7, lab, b"lab"))
    hints = args.media / "hints.bin"
    if hints.is_file():
        if not hints.resolve().is_relative_to(args.media.resolve()):
            raise ValueError("invalid hint bank path")
        tracks.append((8, hints, b"hints"))
    story = args.media / "story.bin"
    if story.is_file():
        if not story.resolve().is_relative_to(args.media.resolve()):
            raise ValueError("invalid story bank path")
        tracks.append((11, story, b"story"))
    explore = args.media / "explore.bin"
    if explore.is_file():
        if not explore.resolve().is_relative_to(args.media.resolve()):
            raise ValueError("invalid exploration pack path")
        tracks.append((10, explore, b"explore"))
    if args.atlas:
        tracks.append((9, args.atlas, b"pictures"))
    if args.font:
        tracks.append((5, args.font, b"zh24"))
    if not 1 <= len(tracks) <= MAX_TRACKS:
        raise ValueError(f"need 1–{MAX_TRACKS} tracks, found {len(tracks)} in {args.media}")
    entries = bytearray(HEADER.pack(MAGIC, len(tracks)))
    data = bytearray()
    base = HEADER.size + ENTRY.size * len(tracks)
    for kind, path, name in tracks:
        data.extend(bytes(-len(data) % 4))
        offset = base + len(data)
        free = args.max_bytes - offset
        if free < 2:
            raise ValueError(f"library full before {path.name}")
        # Decode just enough extra material to reject oversized inputs rather than truncating silently.
        limit = min(args.clip_seconds, free / (SAMPLE_RATE * 2) + 1)
        try:
            if kind == 9:
                raw = path.read_bytes()
                if not 0 < len(raw) <= 512*1024:
                    raise ValueError("invalid picture atlas size")
                block = zlib.compress(raw, 9)
            elif kind == 10:
                block = path.read_bytes()
                if (not 8 < len(block) <= 512*1024 or
                        not block.startswith(struct.pack("<4sI", b"HZ01", 12))):
                    raise ValueError("invalid exploration deck")
            elif kind == 11:
                block = check_story(path.read_bytes())
            elif kind == 8:
                block = check_hints(path.read_bytes())
            elif kind == 7:
                block = lab_audio(path, args.lab_extra)
            elif kind == 6:
                block = path.read_bytes()
                if (len(block) > 512*1024 or len(block) < 16 or
                        not block.startswith(b"RE01") or block[8:12] != b"HZ01"):
                    raise ValueError("invalid reading pack")
                # Wrap the complete pack, including every sample and stroke.
                packed = struct.pack("<4sI", b"REZ1", len(block)) + zlib.compress(block, 9)
                if len(packed) < len(block):
                    block = packed
            elif kind == 5:
                block = path.read_bytes()
                if len(block) < 8 or block[:4] != b"BX24":
                    raise ValueError("invalid caption font")
                count = struct.unpack_from("<I", block, 4)[0]
                if not 1 <= count <= 8192 or len(block) < 8 + count * 146:
                    raise ValueError("invalid caption glyph count")
            else:
                block = video(path, limit, args.quality, free) if kind == 1 else sound(path, limit)
        except (ValueError, subprocess.TimeoutExpired) as exc:
            raise ValueError(f"{path.name}: {exc}") from exc
        if len(block) > free:
            raise ValueError(f"{path.name}: library full, shorten the clip or remove other tracks")
        entries.extend(ENTRY.pack(kind, offset, len(block), 0, name))
        data.extend(block)
        print(f"{path.parent.name}/{path.name}  {len(block)} bytes")
    return entries + data


def save(output, blob):
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as tmp:
        path = Path(tmp.name)
        try:
            tmp.write(blob)
            tmp.close()
            path.replace(output)
        finally:
            path.unlink(missing_ok=True)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font", type=Path)
    parser.add_argument("--atlas", type=Path, help="Native reading picture atlas")
    parser.add_argument("--lab-extra", type=Path, help="Local ADPCM alternates for welcome, bell and balance")
    parser.add_argument("--media", type=Path, default=PROJECT / "media")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--max-bytes", type=lambda x: int(x, 0), default=MAX_BYTES)
    parser.add_argument("--quality", type=int, default=10, help="JPEG quantizer 2–31, higher means smaller")
    parser.add_argument("--clip-seconds", type=float, default=None, help="limit each imported item")
    args = parser.parse_args(argv)
    if not 1 <= args.max_bytes <= MAX_BYTES or not 2 <= args.quality <= 31:
        parser.error(f"max-bytes must be 1–{MAX_BYTES}, quality must be 2–31")
    if args.clip_seconds is None:
        args.clip_seconds = math.inf
    elif not math.isfinite(args.clip_seconds) or args.clip_seconds < 0.1:
        parser.error("clip-seconds must be a finite number >= 0.1")
    if args.output.suffix.lower() != ".bin":
        parser.error("output filename must end in .bin")
    try:
        blob = assemble(args)
        save(args.output, blob)
    except (OSError, ValueError) as exc:
        print(f"Cannot build library: {exc}", file=sys.stderr)
        return 1
    print(f"{args.output}: {len(blob)} / {args.max_bytes} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

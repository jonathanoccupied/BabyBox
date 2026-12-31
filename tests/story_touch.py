"""Play every route on the native simulator and check each decoded voice cue."""
import argparse
from io import BytesIO
import os
from pathlib import Path
import re
from urllib.parse import urlsplit

from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]


def durations():
    data = (ROOT / "media/story.bin").read_bytes()
    assert data.startswith(b"ST01")
    cursor, sizes = 4, []
    while cursor < len(data):
        length = int.from_bytes(data[cursor:cursor+2], "little")
        sizes.append(4 * length)  # Two 8 kHz samples per byte, doubled to 16 kHz.
        cursor += length + 6
    assert len(sizes) == 13 and cursor == len(data)
    return sizes


def exercise(page, args):
    page.goto(args.url)
    screen = page.locator("canvas#screen")
    page.wait_for_timeout(1000)
    sizes = durations()
    captions, endings = {}, set()
    args.out.mkdir(parents=True, exist_ok=True)

    def capture(filename=None):
        png = screen.screenshot(timeout=5000)
        if filename:
            (args.out / (filename + ".png")).write_bytes(png)
        with Image.open(BytesIO(png)) as frame:
            assert frame.size == (480, 480)
            return frame.convert("RGB")

    def tap(x, y, cue=None, filename=None):
        offset = args.sim_log.stat().st_size
        screen.click(position={"x": x, "y": y}, delay=90)
        page.wait_for_timeout(550 if x in (240, 51) else 290)
        frame = capture(filename)
        with args.sim_log.open("rb") as log:
            log.seek(offset)
            decoded = re.findall(rb"sim-audio samples=(\d+)", log.read())
        expected = [] if cue is None else [sizes[cue]]
        assert list(map(int, decoded)) == expected, (cue, decoded, expected)
        if cue is not None:
            caption = frame.crop((32, 281, 448, 323)).tobytes()
            assert captions.setdefault(cue, caption) == caption, cue
        return frame

    home = capture("home")
    intro = tap(240, 400, 0, "choose")
    assert intro != home
    for route in range(16):
        duck, fog, helper, sky = [(route >> bit) & 1 for bit in range(4)]
        end = 9 + duck + 2 * sky
        for side, cue in [(duck, 1 + duck), (fog, 3 + fog), (helper, 5 + 2*fog + helper)]:
            tap(353 if side else 127, 396, cue)
        result = tap(353 if sky else 127, 396, end, f"ending-{route:02}")
        endings.add(end)
        if route == 0:
            tap(429, 49, end)
            tap(127, 49, 5)
            tap(127, 396, end)
        other = tap(127, 396, end + (-2 if sky else 2))
        assert result.crop((32, 281, 448, 323)) != other.crop((32, 281, 448, 323))
        restart = tap(353, 396, 0)
        assert intro.crop((20, 335, 460, 461)) == restart.crop((20, 335, 460, 461))
    assert tap(51, 49, filename="exit") == home
    assert len(set(captions.values())) == 13 and len(endings) == 4
    print("Native GSP story · 16 routes, 13 captions and audio lengths, 4 endings, replay, back, restart, exit PASS")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default="http://127.0.0.1:3222/")
    parser.add_argument("--sim-log", type=Path, required=True)
    parser.add_argument("--out", type=Path, default=Path("build-tests/story-frames"))
    args = parser.parse_args()
    url = urlsplit(args.url)
    if url.scheme != "http" or url.hostname not in ("127.0.0.1", "localhost", "::1"):
        parser.error("Expected a local simulator URL")
    if b"sim-audio silent" not in args.sim_log.read_bytes():
        parser.error("Start GSP with BABYBOX_SIM_SILENT=1 and capture stderr in --sim-log")
    with sync_playwright() as pw:
        chrome = os.getenv("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
        browser = pw.chromium.launch(executable_path=chrome, headless=True)
        try:
            exercise(browser.new_page(viewport={"width": 1280, "height": 970}), args)
        finally:
            browser.close()


if __name__ == "__main__":
    main()

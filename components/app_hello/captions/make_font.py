"""Regenerate the offline BabyBox 24 bitmap atlas. Requires Pillow and LVGL sources."""
from hashlib import sha256
from pathlib import Path
import struct

from PIL import ImageFont

HERE = Path(__file__).resolve().parent
UPSTREAM = (HERE.parents[2] / "managed_components/lvgl__lvgl/scripts/built_in_font"
            / "SourceHanSansSC-Normal.otf")
DIGEST = "1ee89e1669362dee13851129c0a8a791a87521eb4148e5efbf5d26596738e25b"
SIDE = 24


def characters():
    han = {chr(i) for i in range(0x4e00, 0xa000)
           if chr(i).encode("gb2312", errors="ignore")}
    symbols = "，。！？：；、‘’“”（）《》【】…—·￥～℃°％＋－×÷＝□"
    return sorted(han.union(symbols, (chr(i) for i in range(32, 127))))


def raster(font, char):
    mask, (_, top) = font.getmask2(char, mode="L", anchor="ls")
    w, h = mask.size
    left = (SIDE - w) // 2
    y0 = (18 if ord(char) < 128 else 20) + top
    result = bytearray(SIDE * SIDE // 4)
    for row in range(h):
        for column in range(w):
            x, y = left + column, y0 + row
            if 0 <= x < SIDE and 0 <= y < SIDE:
                i = y * SIDE + x
                alpha = (mask[row * w + column] * 3 + 127) // 255
                result[i // 4] |= alpha << ((i % 4) * 2)
    return result


def main():
    if sha256(UPSTREAM.read_bytes()).hexdigest() != DIGEST:
        raise ValueError("Check the font source and license before changing the pinned digest")
    font = ImageFont.truetype(str(UPSTREAM), 23)
    codes = characters()
    result = bytearray(struct.pack("<4sI", b"BX24", len(codes)))
    for char in codes:
        result.extend(struct.pack("<H", ord(char)))
        result.extend(raster(font, char))
    # Ship the original attribution and license inside the installed asset.
    result.extend((HERE / "OFL.txt").read_bytes())
    if len(result) % 2:
        result.extend(b"\n")
    if len(result) > 1200000:
        raise ValueError("Caption atlas exceeds the library allowance")
    (HERE / "zh24.bin").write_bytes(result)
    print(f"{len(codes)} glyphs, {len(result)} bytes, SHA-256 {sha256(result).hexdigest()}")


if __name__ == "__main__":
    main()

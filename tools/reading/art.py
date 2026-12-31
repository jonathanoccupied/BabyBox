"""Compile Iconify Noto SVG paths to the toy's palette/run-length sprite format.
Usage: python3 tools/reading/art.py path/to/@iconify-json/noto/icons.json
Requires @iconify-json/noto 1.2.10, rsvg-convert and Pillow.
"""
import json
import sys
import subprocess
from itertools import groupby
from io import BytesIO
from pathlib import Path
from struct import pack
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def encode(svg, w, h):
    png = subprocess.check_output(['rsvg-convert', '-b', '#fff8e7', '-w', str(w), '-h', str(h)], input=svg)
    # Only the asset compiler knows PNG. Each byte on flash carries one
    # palette index and a run length, so no decoder or heap is needed at play.
    sprite = Image.open(BytesIO(png)).convert('RGB').quantize(16, dither=Image.Dither.NONE)
    palette = bytes(sprite.getpalette()).ljust(48, b'\0')
    block = bytearray(pack('<BB', w, h))
    for r,g,b in zip(palette[::3],palette[1::3],palette[2::3]):
        block += pack('<H', ((r>>3)<<11) | ((g>>2)<<5) | (b>>3))
    for color, group in groupby(sprite.tobytes()):
        n = sum(1 for _ in group)
        while n:
            step=min(16,n)
            block.append((color<<4)|(step-1))
            n-=step
    return block


def main(filename):
    icons = json.loads(Path(filename).read_bytes())
    bank = bytearray()
    def add(key, data):
        bank.extend(pack('<8sH',key.encode(),len(data)) + data)
    add('鱼',encode((HERE/'fish.svg').read_bytes(),240,152))
    for line in (HERE/'art.txt').read_text().splitlines():
        term, name = line.split()
        icon = icons['icons'][name]
        w=icon.get('width',icons.get('width',16))
        h=icon.get('height',icons.get('height',16))
        svg=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}">{icon["body"]}</svg>'
        side=140 if term in '山兔猫水日月鸟' else 84
        add(term,encode(svg.encode(),side,side))
    (ROOT/'components/app_hello/reading/pictures.bin').write_bytes(bank)
    print('Picture bytes',len(bank))


if __name__=='__main__':
    main(sys.argv[1])

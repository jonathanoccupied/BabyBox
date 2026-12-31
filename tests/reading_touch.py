"""Drive the actual native UI in GSP. No pairing or physical toy needed."""
from pathlib import Path
import argparse
import os
from playwright.sync_api import sync_playwright
from PIL import Image

parser = argparse.ArgumentParser()
parser.add_argument('--url',default='http://127.0.0.1:3222/')
args = parser.parse_args()
out = Path('build-tests/literacy-frames')
out.mkdir(exist_ok=True,parents=True)


def check(page):
    page.goto(args.url)
    page.wait_for_timeout(980)
    canvas=page.locator('canvas#screen')
    def capture(name,delay=360):
        page.wait_for_timeout(delay)
        f=out/(name+'.png')
        canvas.screenshot(path=f,timeout=5000)
        with Image.open(f) as img:
            assert img.size==(480,480)
            return img.convert('RGB')
    def tap(x,y):
        canvas.click(position=dict(x=x,y=y),delay=90)
    def glyph(img,cx,cy,size):
        # Compare normalized masks with the actual demonstration, irrespective
        # of the random side and screenshot subpixel rounding.
        return [img.getpixel((cx+i*size//48,cy+j*size//48))[0]<80
                for j in range(-21,22) for i in range(-21,22)]
    home=capture('home')
    tap(115,373)
    for i in range(3):
        shown=capture(f'{i}-look',600)
        tap(423,56)
        assert shown.tobytes()==capture(f'{i}-hear').tobytes()
        tap(411,409)
        question=capture(f'{i}-choose',670)
        source=glyph(shown,235,361,204)
        def error(x):
            return sum(a!=b for a,b in zip(source,glyph(question,x,369,164)))
        a,b=error(123),error(356)
        assert abs(a-b)>35,(a,b)
        x=123 if a<b else 356
        if i==0:
            tap(479-x,361)
            retry=capture('retry')
            assert retry.tobytes()!=question.tobytes()
            tap(479-x,361)
            assert retry.tobytes()==capture('retry-held').tobytes()
        tap(x,361)
        answer=capture(f'{i}-found',165)
        assert answer.tobytes()!=question.tobytes()
        writing=capture(f'{i}-writing',665)
        final=capture(f'{i}-done',2950)
        assert writing.tobytes()!=final.tobytes()!=question.tobytes()
        if i==0:
            tap(237,231)
            assert capture('pen-replay').tobytes()!=final.tobytes()
            page.wait_for_timeout(3050)
        tap(411,409)
    stars=capture('collect')
    tap(70,222)
    assert capture('read-again').tobytes()==stars.tobytes()
    tap(412,410)
    assert capture('next-round').tobytes()!=stars.tobytes()
    tap(53,55)
    assert capture('back').tobytes()==home.tobytes()
    print('Native GSP: 3 cards, one assisted, two direct, replay, next round, home PASS')


with sync_playwright() as p:
    browser=p.chromium.launch(executable_path=os.getenv('CHROME','/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'),headless=True)
    try:
        check(browser.new_page(viewport=dict(width=1280,height=970)))
    finally:
        browser.close()

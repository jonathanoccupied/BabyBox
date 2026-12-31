"""After reading_touch, bridge its native results into an isolated Studio.

Use the two BABYBOX_SIM_* fixture paths documented in tools/reading.
This test does not use a real credential, household data or a paired device.
"""
import argparse
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import time

from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/studio'))
from learning import Learning
from lessons import pack


def import_round(path, answers):
    events = [line.split('\t') for line in answers.read_text().splitlines()[-3:]]
    assert events == [['鱼','1','1'], ['山','0','1'], ['小','0','1']], events
    db = Learning(path)
    owner = bytes(32)
    for i, (term, hint, preview) in enumerate(events):
        event = dict(id=f'{i:032x}', term=term, at=int(time.time()),
                     helped=hint == '1', preview=preview == '1')
        assert db.record(owner, event)
        assert db.record(owner, event)
    report = Learning(path).summary(owner)
    assert report['counts'] == dict(totalCharacters=3000, characters=3, familiar=0,
                                    learning=3, unstarted=2997, words=0,
                                    independent=2, helped=1, due=0)
    intervals = {item['term']: item['due']-item['last'] for item in report['items']}
    assert intervals == {'鱼':1800, '山':86400, '小':86400}
    assert not Learning(path).summary(bytes([1])*32)['items']
    assert db.deck(owner)[:3] == list('兔猫水')
    print('Native answers → isolated Studio, replay deduplication, intervals and next round PASS')
    return db.packet(owner)


def check(page, url, deck, next_round):
    page.goto(url)
    page.wait_for_timeout(1000)
    canvas = page.locator('canvas#screen')
    def tap(x,y):
        canvas.click(position={'x':x,'y':y},delay=90)
        page.wait_for_timeout(660)
    def shot(name):
        dest = deck.parent / 'literacy-frames' / (name + '.png')
        canvas.screenshot(path=dest, timeout=5000)
        with Image.open(dest) as img:
            return img.convert('RGB')
    def ink(img, rect):
        return sum(img.crop(rect).getchannel("R").histogram()[:80])
    cards = ['小兔','小猫','小兔跳','小猫叫','小鱼游水','小兔吃菜','山','小','鱼']
    for name, data in [('next-deck',next_round), ('word',pack(cards)),
                       ('phrase',pack(cards[2:]+cards[:2],reviews={'小兔跳'})),
                       ('four',pack(cards[4:]+cards[:4],reviews={'小鱼游水'}))]:
        deck.write_bytes(data)
        tap(115,373)
        if name in ('word','next-deck'):
            assert ink(shot(name+'-look'),(98,275,370,455)) > 500
            tap(411,409)
        img = shot(name+'-choice')
        if name in ('phrase','four'):
            assert ink(img,(30,223,450,330)) > 900
            assert ink(img,(30,358,450,455)) > 900
        else:
            assert ink(img,(22,286,221,451)) > 500
            assert ink(img,(255,286,456,451)) > 500
        tap(53,55)
    print('Native follow-up, two-character words and direct 3/4-character reviews PASS')


def main(url):
    out = ROOT / 'build-tests'
    deck = out / 'reading-demo.hz'
    with TemporaryDirectory() as tmp:
        packet = import_round(Path(tmp), out / 'reading-answers.tsv')
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=os.getenv('CHROME',
            '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'),headless=True)
        try:
            with deck.open('xb'):
                pass
            try:
                check(browser.new_page(viewport=dict(width=1280,height=970)),url,deck,packet)
            finally:
                deck.unlink()
        finally:
            browser.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--url',default='http://127.0.0.1:3222/')
    main(parser.parse_args().url)

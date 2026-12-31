"""Exercise the five real C worlds and the mixed trail via touch on a native GSP simulator."""
import argparse
import os
from pathlib import Path
from PIL import Image
from playwright.sync_api import sync_playwright


def count(image, rect, color):
    colors = image.crop(rect).getcolors(480 * 480)
    return sum(n for n, rgb in colors if max(abs(a-b) for a,b in zip(rgb,color)) <= 8)


class Lab:
    def __init__(self, page, url, output, control=None):
        self.page = page
        self.output = output
        output.mkdir(exist_ok=True, parents=True)
        page.goto(url)
        self.canvas = page.locator("canvas#screen")
        self.home = self.shot("home", 1000)
        self.control = control
        if control:
            self.settings()
        self.tap(38, 240)
        self.menu = self.shot("menu",850)
        assert count(self.menu, (252,300,456,430), (159,150,232)) > 5000
        self.tap(422, 56)
        assert self.shot("hear-menu") == self.menu

    def shot(self, name, delay=360):
        self.page.wait_for_timeout(delay)
        path = self.output / (name + ".png")
        self.canvas.screenshot(path=path, timeout=5000)
        with Image.open(path) as image:
            assert image.size == (480,480)
            return image.convert("RGB")

    def tap(self, x, y):
        self.canvas.click(position=dict(x=x,y=y), delay=80)

    def drag(self, start, end, hold=None):
        bounds = self.canvas.bounding_box()
        def move(x, y):
            self.page.mouse.move(bounds["x"] + x, bounds["y"] + y)
        move(*start)
        self.page.mouse.down()
        for i in range(1, 11):
            move(*(a+(b-a)*i/10 for a,b in zip(start,end)))
            self.page.wait_for_timeout(25)
        frame = self.shot(hold, 150) if hold else None
        self.page.mouse.up()
        return frame

    def back(self, name):
        self.tap(58,56)
        assert self.shot(name + "-back") == self.menu

    def hardware(self, key, roll=0):
        self.control.write_text(f"{key} {roll}\n")
        self.page.wait_for_timeout(200)

    def settings(self):
        self.hardware(1)
        panel=self.shot("settings")
        assert count(panel, (110,203,380,255), (9,172,157)) > 1400
        self.drag((339,230),(156,230))
        assert self.shot("quiet") != panel
        self.tap(339,230)
        self.tap(340,405)
        assert self.shot("timer") != panel
        self.tap(256,144)
        network=self.shot("wifi")
        assert count(network, (190,362,451,448),(9,172,157)) > 8000
        self.tap(86,403)
        self.hardware(2)
        assert self.shot("closed") == self.home

    def next_stage(self, name, stage):
        self.tap(325,410)
        image=self.shot(f"{name}-{stage}")
        assert count(image,(126,24,356,75),(255,255,255))>4400
        return image

    def complete(self, name):
        for stage in (2,3):
            start=self.next_stage(name,stage)
            if name=="ramp":
                if stage==3 and self.control:
                    self.tap(158,230)
                    self.hardware(2,95)
                    self.page.wait_for_timeout(2000)
                    self.hardware(2)
                else:
                    self.tap(91,140)
            if name=="pond":
                for _ in range(stage):
                    self.tap(80 if stage==2 else 240,160)
                    self.page.wait_for_timeout(1850)
            if name=="beam":
                x=176 if stage==2 else 112
                self.drag((x,190),(288-x,190))
            if name=="shadow":
                self.drag((270 if stage==2 else 155,250),(188 if stage==2 else 225,250))
            finished=self.shot(f"{name}-{stage}-solved",2100)
            assert finished != start
            assert count(finished,(345,359,369,393),(255,255,255)) > count(start,(345,359,369,393),(255,255,255))
        self.tap(325,410)
        fourth=self.shot(name+"-advanced")
        assert fourth!=self.menu
        self.tap(422,56)
        assert self.shot(name+"-hint")!=fourth
        self.tap(235,297)
        self.page.wait_for_timeout(205)
        self.tap(240,56)
        grid=self.shot(name+"-picker")
        assert grid!=fourth
        self.tap(422,56)
        assert self.shot(name+"-picker2")!=grid
        self.tap(415,426)
        assert self.shot(name+"-last")!=fourth
        self.tap(325,410)
        self.menu=self.shot(name+"-finished")
        assert count(self.menu,(252,300,456,430),(159,150,232))>5000

    def ramp(self):
        self.tap(126,196)
        start = self.shot("ramp")
        red = (255,103,95)
        assert count(start, (50,114,131,196), red) > 2000
        low = self.drag((91,155),(158,282),"low")
        assert count(low,(119,243,197,321),red) > 2000
        retry = self.shot("retry",1700)
        assert count(retry,(105,131,173,218),(22,141,135)) > 180
        settled = self.shot("valley",3300)
        assert count(settled,(201,309,280,389),red) > 2000
        high = self.drag((240,348),(91,155),"raised")
        assert count(high,(50,114,131,196),red) > 2000
        rolling = self.shot("rolling",310)
        assert rolling != retry and rolling != start
        result = self.shot("ding",1100)
        assert count(result,(335,131,407,205),(255,148,84)) > 280
        self.tap(155,410)
        assert self.shot("ramp-reset") == start
        self.complete("ramp")

    def pond(self):
        self.tap(353,196)
        empty = self.shot("tray")
        self.tap(101,160)
        self.page.wait_for_timeout(820)
        self.drag((240,160),(240,293),"held-duck")
        self.page.wait_for_timeout(920)
        self.tap(377,160)
        full = self.shot("pond",1550)
        assert count(full,(58,220,146,304),(236,157,74)) > 1000
        assert count(full,(184,221,300,307),(255,218,57)) > 650
        assert count(full,(320,378,436,446),(130,135,161)) > 600
        self.tap(155,410)
        assert self.shot("empty") == empty
        self.complete("pond")

    def beam(self):
        self.tap(126,378)
        tilted = self.shot("tilt")
        self.tap(368,130)
        balanced = self.shot("level",1300)
        green = (24,174,164)
        assert count(tilted,(55,227,425,245), green) < 3900
        assert count(balanced,(55,227,425,245), green) > 5100
        self.tap(155,410)
        assert self.shot("scale-reset") == tilted
        self.drag((112,190),(176,190),"move-blocks")
        lever = self.shot("lever",1300)
        assert count(lever,(55,227,425,245), green) > 5100 and lever != balanced
        assert count(lever,(290,90,440,177),(231,99,80)) == 0
        self.complete("beam")

    def shadows(self):
        self.tap(353,378)
        start = self.shot("rabbit")
        self.drag((196,250),(303,250),"moving-rabbit")
        small = self.shot("small")
        self.tap(303,250)
        large = self.shot("large")
        def area(image):
            return count(image,(292,90,466,411),(89,70,120))
        assert area(large) > area(start) > area(small) > 2500
        assert area(large) > 3 * area(small)
        self.tap(422,56)
        assert self.shot("hear-shadow") == large
        self.tap(155,410)
        assert self.shot("shadow-reset") == start
        self.complete("shadow")

    def engineer(self):
        self.tap(166,53)
        start=self.shot("circuits")
        self.tap(170,155)
        self.page.wait_for_timeout(240)
        self.tap(290,296)
        solved=self.shot("light-on",720)
        assert count(solved,(405,175,478,265),(255,179,20))>800
        assert start!=solved
        for i,name in enumerate(("pipes","program","magnet","pattern"),1):
            self.tap(240,56)
            self.page.wait_for_timeout(255)
            self.tap(240,140+i*72)
            assert self.shot(name)!=solved
        self.tap(58,56)
        self.menu=self.shot("five-worlds")
        self.tap(312,50)
        first=self.shot("journey")
        assert first!=self.menu
        self.tap(325,410)
        assert self.shot("journey-next")!=first
        self.back("journey")

    def exit(self):
        self.tap(126,196)
        variant=self.shot("variant")
        assert count(variant,(390,172,450,229),(255,103,95)) > 240
        self.tap(240,56)
        self.page.wait_for_timeout(240)
        self.tap(239,140)
        assert count(self.shot("replay-one"),(119,243,197,321),(255,103,95))>2000
        self.back("variant")
        self.tap(58,56)
        assert self.shot("home-again",550) == self.home
        self.drag((64,173),(350,173))
        assert self.shot("slide-in",550) == self.menu
        self.tap(58,56)
        assert self.shot("home-final",550) == self.home


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--url",default="http://127.0.0.1:3222/")
    parser.add_argument("--out",type=Path,default=Path("build-tests/lab-frames"))
    parser.add_argument("--control",type=Path,help="Fresh test file specified by BABYBOX_SIM_INPUT")
    args = parser.parse_args()
    if args.control and args.control.exists():
        parser.error("--control must be an unused path")
    with sync_playwright() as pw:
        browser = pw.chromium.launch(headless=True,executable_path=os.getenv("CHROME",
            "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"))
        try:
            app = Lab(browser.new_page(viewport=dict(width=1280,height=970)),args.url,args.out,args.control)
            for experiment in (app.ramp,app.pond,app.beam,app.shadows,app.engineer,app.exit):
                experiment()
                print(experiment.__name__, "PASS", flush=True)
        finally:
            browser.close()


if __name__ == "__main__":
    main()

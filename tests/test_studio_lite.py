"""Validate the Cloudflare output and exercise the built app offline."""
import mimetypes
import os
from pathlib import Path
import unittest
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
SITE = ROOT / ".cloudflare/output/v1/workers/default/assets"
ORIGIN = "https://studio.example.invalid"


class Lite(unittest.TestCase):
    def test_publish_only_ui(self):
        files = [p for p in SITE.rglob("*") if p.is_file()]
        self.assertEqual(len(files), 7, "Run npm run build. Review any changed asset list.")
        for path in files:
            self.assertFalse(path.is_symlink())
            self.assertRegex(path.relative_to(SITE).as_posix(),
                             r"^(_headers|index\.html|assets/(index-[\w-]+\.(js|css)|"
                             r"(cub|television|reading-book)-[\w-]+\.png))$")
        headers = (SITE / "_headers").read_text()
        self.assertIn("connect-src 'none'", headers)
        self.assertIn("frame-ancestors 'none'", headers)

    def test_course_and_library(self):
        from playwright.sync_api import sync_playwright, expect
        headers = dict(h.strip().split(": ", 1) for h in (SITE / "_headers").read_text().splitlines()[1:])
        rejected = []

        def load(route):
            req = route.request
            name = urlsplit(req.url).path.lstrip("/") or "index.html"
            path = (SITE / name).resolve()
            if (req.method != "GET" or not req.url.startswith(ORIGIN + "/") or
                    not path.is_relative_to(SITE) or not path.is_file()):
                rejected.append(name)
                return route.abort()
            route.fulfill(path=path, content_type=mimetypes.guess_type(name)[0], headers=headers)

        with sync_playwright() as pw:
            chrome = Path("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
            browser = pw.chromium.launch(executable_path=str(chrome) if chrome.is_file() else None)
            tab = browser.new_context(has_touch=True, viewport={"width": 1200, "height": 848}).new_page()
            tab.set_default_timeout(4000)
            tab.context.route("**/*", load)
            tab.on("pageerror", lambda exc: rejected.append(str(exc)))
            tab.add_init_script("""if (!localStorage.getItem("babybox.reading.v1")) {
              localStorage.setItem("babybox.reading.v1", JSON.stringify({"小":"known"}));
            }""")
            tab.goto(ORIGIN + "/#play")
            self.check_play(tab, expect)
            self.check_story(tab, expect)
            tab.locator("#read").click()
            self.check_marks(tab, expect)
            expect(tab.locator("#cards strong").first).to_have_text("鱼")
            expect(tab.locator("#counts")).to_contain_text("3635")
            if os.getenv("BABYBOX_LITE_PREVIEW"):
                tab.screenshot(path=os.environ["BABYBOX_LITE_PREVIEW"])
            tab.locator("#next").click()
            tab.locator("#prev").click()
            tab.locator("#stage").select_option("看图启蒙")
            tab.locator("#query").fill("小鱼")
            tab.locator("#cards article").first.get_by_text("想练习").click()
            expect(tab.locator("#counts")).to_contain_text("想练习 1")
            tab.reload()
            tab.locator("#filter").select_option("practice")
            expect(tab.locator("#cards strong")).to_have_text("鱼")
            tab.locator("#cards button").last.click()
            expect(tab.locator("#counts")).to_contain_text("已认识 1")
            tab.locator("#filter").select_option("known")
            tab.locator("#cards button").last.click()
            expect(tab.locator("#cards p")).to_be_visible()
            self.check_profiles(tab, expect)
            self.check_media(tab, expect)
            self.assertEqual(rejected, [])
            browser.close()

    def check_play(self, tab, expect):
        world = tab.locator("#world")
        expect(world).to_be_visible()
        expect(tab.locator("#sound")).to_have_attribute("aria-pressed", "false")
        if os.getenv("BABYBOX_PLAY_PREVIEW"):
            for width in (1200, 390, 320):
                tab.set_viewport_size({"width":width, "height":1100})
                tab.evaluate("window.scrollTo(0,0)")
                tab.screenshot(path=os.environ["BABYBOX_PLAY_PREVIEW"] + str(width) + ".png", full_page=True, animations="disabled")
            tab.set_viewport_size({"width":1200, "height":848})
        bounds = world.bounding_box()
        def point(x, y):
            return (bounds["x"] + bounds["width"] * x / 480,
                    bounds["y"] + bounds["height"] * (y - 45) / 375)
        tab.mouse.move(*point(108, 191))
        tab.mouse.down()
        tab.mouse.move(*point(190, 323), steps=5)
        low = tab.locator("#ball").get_attribute("transform")
        tab.mouse.move(*point(91, 155), steps=5)
        assert low != tab.locator("#ball").get_attribute("transform")
        expect(tab.locator("#save-card")).to_be_disabled()
        tab.mouse.up()
        expect(tab.locator("#result")).to_contain_text("叮")
        expect(tab.locator("#save-card")).to_be_disabled()
        expect(tab.locator("#save-card")).to_be_enabled(timeout=6000)
        tab.locator("#save-card").click()
        tab.locator("#pass").click()
        expect(tab.locator("#result")).to_contain_text("换你")
        expect(tab.locator("#peak")).to_have_attribute("visibility", "hidden")
        tab.locator("#bear").tap()
        expect(tab.locator("#quiet")).to_have_attribute("aria-pressed", "true")
        if os.getenv("BABYBOX_PLAY_PREVIEW"):
            tab.screenshot(path=os.environ["BABYBOX_PLAY_PREVIEW"] + "sleep.png", full_page=True, animations="disabled")
        tab.locator("#low").click()
        expect(tab.locator("#result")).to_contain_text("安静")
        tab.reload()
        tab.locator("#replay").click()
        expect(tab.locator("#result")).to_contain_text("叮")
        expect(tab.locator("#ring")).to_have_attribute("aria-pressed", "true")
        tab.locator("#sound").click()
        expect(tab.locator("#sound")).to_have_attribute("aria-pressed", "true")
        tab.locator("#high").click()
        tab.locator("#read").click()
        tab.locator("#play").click()
        expect(tab.locator("#save-card")).to_be_disabled()
        tab.locator("#sound").click()
        tab.emulate_media(reduced_motion="reduce")
        tab.locator("#quiet").click()
        tab.locator("#height").press("Home")
        tab.locator("#height").press("Enter")
        expect(tab.locator("#save-card")).to_be_enabled()
        tab.set_viewport_size({"width":320,"height":720})
        self.assertTrue(tab.evaluate("document.documentElement.scrollWidth <= innerWidth"))
        tab.set_viewport_size({"width":1200,"height":848})

    def check_story(self, tab, expect):
        tab.locator("#story").click()
        expect(tab.locator("#story-title")).to_have_text("纸船送星星")
        for width, choices in ((1200, "0000"), (390, "1111"), (320, "0110")):
            tab.set_viewport_size({"width": width, "height": 844})
            for stage in range(5):
                expect(tab.locator("#chapter")).to_contain_text(str(stage + 1))
                self.assertTrue(tab.evaluate("document.documentElement.scrollWidth <= innerWidth"))
                if os.getenv("BABYBOX_PLAY_PREVIEW") and stage in (0, 2, 4):
                    tab.screenshot(path=os.environ["BABYBOX_PLAY_PREVIEW"] +
                                   f"story-{width}-{stage}.png", animations="disabled")
                if stage < 4:
                    tab.locator("#options button").nth(int(choices[stage])).tap()
            expect(tab.locator("#tale")).to_contain_text("小鸭" if choices[0] == "1" else "灯塔")
            expect(tab.locator("#star-location")).to_have_attribute(
                "data-place", "sky" if choices[3] == "1" else "tower")
            tab.locator("#another-ending").click()
            expect(tab.locator("#star-location")).to_have_attribute(
                "data-place", "nest" if choices[3] == "1" else "sky")
            tab.locator("#previous-scene").click()
            expect(tab.locator("#chapter")).to_contain_text("4")
            tab.locator("#restart-story").click()
            expect(tab.locator("#chapter")).to_contain_text("1")
        tab.set_viewport_size({"width":1200,"height":848})
        tab.reload()
        expect(tab.locator("#chapter")).to_contain_text("1")
        expect(tab.locator("#world")).to_be_hidden()

    def check_marks(self, tab, expect):
        expect(tab.locator("#counts")).to_contain_text("已认识 1")
        tab.locator("#cards article").nth(2).get_by_text("已认识").click()
        expect(tab.locator("#counts")).to_contain_text("已认识 0")
        other = tab.context.new_page()
        other.goto(ORIGIN + "/#read")
        expect(other.locator("#cards strong").first).to_have_text("鱼")
        def choose(page, index, choice):
            page.locator("#cards article").nth(index).get_by_text(choice).click()
        choose(tab, 0, "想练习")
        expect(tab.locator("#counts")).to_contain_text("想练习 1")
        choose(other, 1, "已认识")
        expect(other.locator("#counts")).to_contain_text("已认识 1")
        tab.reload()
        expect(tab.locator("#counts")).to_contain_text("想练习 1 · 已认识 1")
        choose(other, 0, "已认识")
        expect(other.locator("#counts")).to_contain_text("已认识 2")
        choose(tab, 0, "想练习")
        expect(tab.locator("#mark-info")).to_contain_text("鱼")
        expect(tab.locator("#counts")).to_contain_text("已认识 2")
        with tab.expect_download() as export:
            tab.locator("#export").click()
        data = export.value.path().read_bytes()
        choose(tab, 0, "已认识")
        expect(tab.locator("#counts")).to_contain_text("已认识 1")
        tab.locator("#backup").set_input_files({"name":"marks.json","mimeType":"application/json","buffer":data})
        expect(tab.locator("#merge")).to_be_visible()
        expect(tab.locator("#counts")).to_contain_text("已认识 1")
        tab.locator("#merge").click()
        expect(tab.locator("#counts")).to_contain_text("已认识 2")
        tab.locator("#undo").click()
        expect(tab.locator("#counts")).to_contain_text("已认识 1")
        choose(tab, 1, "已认识")
        expect(tab.locator("#counts")).to_contain_text("已认识 0")
        other.close()
        tab.reload()

    def check_profiles(self, tab, expect):
        def switch(user):
            with tab.expect_navigation(wait_until="domcontentloaded"):
                tab.locator("#profile").select_option(user)
            expect(tab.locator("#profile")).to_have_value(user)

        def assert_count(practice=0, known=0):
            expect(tab.locator("#counts")).to_contain_text(f"想练习 {practice} · 已认识 {known}")

        def set_mark():
            tab.locator("#cards article").first.get_by_text("想练习").click()
            assert_count(1)

        switch("sprout")
        assert_count()
        expect(tab.locator("#replay")).to_be_disabled()
        set_mark()
        tab.locator("#play").click()
        tab.locator("#quiet").click()
        tab.locator("#low").click()
        tab.locator("#save-card").click()
        switch("star")
        expect(tab.locator("#replay")).to_be_disabled()
        tab.locator("#read").click()
        assert_count()
        expect(tab.locator("#undo")).to_be_disabled()
        tab.locator("#library").click()
        switch("guest")
        expect(tab.locator("#media")).to_be_hidden()
        expect(tab.locator("#library")).to_be_disabled()
        expect(tab.locator("#replay")).to_be_disabled()
        tab.goto(ORIGIN+"/#library")
        expect(tab.locator("#media")).to_be_hidden()
        tab.locator("#read").click()
        set_mark()
        switch("family")
        assert_count()
        expect(tab.locator("#replay")).to_be_enabled()
        tab.locator("#play").click()
        tab.locator("#replay").click()
        expect(tab.locator("#ring")).to_have_attribute("aria-pressed","true")
        switch("sprout")
        tab.locator("#replay").click()
        expect(tab.locator("#quiet")).to_have_attribute("aria-pressed","true")
        tab.locator("#read").click()
        assert_count(1)
        switch("guest")
        assert_count()
        switch("family")

    def check_media(self, tab, expect):
        tab.locator("#library").click()
        with tab.expect_file_chooser() as dialog:
            tab.locator("#add").click()
        dialog.value.set_files(str(ROOT / "docs/assets/ramp.png"))
        expect(tab.locator("#items img")).to_have_js_property("naturalWidth", 480)
        tab.once("dialog", lambda d: d.accept("纸船"))
        tab.get_by_text("改名").click()
        expect(tab.locator("#items b")).to_have_text("纸船")
        tab.reload()
        tab.locator("#library").click()
        expect(tab.locator("#items b")).to_have_text("纸船")
        tab.locator("#find").fill("小鸭")
        expect(tab.locator("#items b")).to_have_count(0)
        tab.locator("#find").fill("")
        tab.once("dialog", lambda d: d.accept())
        tab.get_by_text("移除").click()
        expect(tab.locator("#items b")).to_have_count(0)
        tab.set_viewport_size({"width": 320, "height": 720})
        for selector in ("#library", "#read"):
            tab.locator(selector).click()
            self.assertTrue(tab.evaluate("document.documentElement.scrollWidth <= innerWidth"))


if __name__ == "__main__":
    unittest.main()

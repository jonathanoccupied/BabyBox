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
            tab = browser.new_page(viewport={"width": 1200, "height": 848})
            tab.set_default_timeout(4000)
            tab.route("**/*", load)
            tab.on("pageerror", lambda exc: rejected.append(str(exc)))
            tab.goto(ORIGIN)
            expect(tab.locator("#cards strong").first).to_have_text("鱼")
            expect(tab.locator("#counts")).to_contain_text("3635")
            if os.getenv("BABYBOX_LITE_PREVIEW"):
                tab.screenshot(path=os.environ["BABYBOX_LITE_PREVIEW"])
            tab.locator("#next").click()
            tab.locator("#prev").click()
            tab.locator("#stage").select_option("看图启蒙")
            tab.locator("#query").fill("小鱼")
            tab.locator("#cards article").first.get_by_text("想练习").click()
            tab.reload()
            tab.locator("#filter").select_option("practice")
            expect(tab.locator("#cards strong")).to_have_text("鱼")
            tab.locator("#cards button").last.click()
            expect(tab.locator("#counts")).to_contain_text("已认识 1")
            tab.locator("#filter").select_option("known")
            tab.locator("#cards button").last.click()
            expect(tab.locator("#cards p")).to_be_visible()
            self.check_media(tab, expect)
            self.assertEqual(rejected, [])
            browser.close()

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

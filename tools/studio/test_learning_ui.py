"""Exercise the real parent page against an isolated Studio and fake results."""
from hashlib import sha256
import os
from pathlib import Path
import unittest
from unittest.mock import patch

import test_server
from test_learning import TODAY, DAY, result

try:
    from playwright.sync_api import expect, sync_playwright
except ImportError:
    sync_playwright = None


@unittest.skipUnless(sync_playwright, "Optional browser test needs Playwright")
class LearningUI(unittest.TestCase):
    setUp = test_server.Endpoints.setUp

    def test_progress_filters_refresh_and_phone(self):
        with sync_playwright() as playwright, patch("learning.time", return_value=TODAY):
            chrome = Path("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
            browser = playwright.chromium.launch(headless=True, executable_path=str(chrome) if chrome.exists() else None)
            page = browser.new_page(viewport=dict(width=1360, height=940),
                                    http_credentials=dict(username="parent", password="fixture"))
            page.set_default_timeout(3500)
            errors = []
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.goto("http://" + self.http.host + "/")
            page.locator('[data-view="learning"]').click()
            expect(page.locator("#practice-message")).to_contain_text("第一轮")
            expect(page.locator("#picker")).not_to_be_visible()
            expect(page.locator("#next-terms")).to_have_text("鱼山小")
            expect(page.locator("#practice-path")).to_contain_text("看图")
            expect(page.locator("#mastered-count")).to_have_text("0 字")
            expect(page.locator("#new-count")).to_have_text("3,000 字")
            expect(page.locator("#new-grid button").first).to_have_text("鱼")
            page.locator("#new-grid button").first.click()
            expect(page.locator("#character-detail")).to_contain_text("看图启蒙")
            expect(page.locator("#character-detail")).to_contain_text("未开始")
            page.keyboard.press("Escape")
            if os.environ.get("STUDIO_TEST_SHOTS"):
                page.screenshot(path=str(Path(os.environ["STUDIO_TEST_SHOTS"])/"reading-empty.png"),
                                full_page=True)
            digest = sha256(bytes.fromhex(self.key)).digest()
            data = [("鱼", False, -6), ("鱼", False, -5), ("鱼", False, -2), ("山", True, -2),
                    ("兔", False, -2), ("猫", True, -1), ("水", False, -1), ("小", False, -1),
                    ("小兔", True, 0), ("月", False, 0)]
            for i, (term, helped, offset) in enumerate(data):
                stamp = TODAY + offset*DAY - (300-i*25)
                self.app.learning.record(digest, dict(result(i, term, helped, stamp), preview=i not in (1, 2)))
            page.get_by_role("button",name="刷新识字进度").click()
            expect(page.locator("#mastered-count")).to_have_text("1 字")
            expect(page.locator("#mastered-grid")).to_have_text("鱼")
            expect(page.locator("#learning-count")).to_have_text("6 字")
            expect(page.locator("#new-count")).to_have_text("2,993 字")
            expect(page.locator("#new-grid button").first).to_have_text("日")
            page.locator("#mastered-grid button").click()
            expect(page.locator("#character-detail")).to_contain_text("小鱼")
            expect(page.locator("#character-detail")).to_contain_text("已学会")
            page.locator("#character-detail [data-close]").click()
            # A detail opened while a refresh is in flight belongs to the old snapshot.
            with page.expect_response("**/api/learning"):
                page.evaluate("""() => {
                    document.querySelector('#refresh-button').click();
                    document.querySelector('#mastered-grid button').click();
                }""")
            expect(page.locator("#character-detail")).not_to_be_visible()
            expect(page.locator("#character-info")).to_be_empty()
            page.locator("#new-next").click()
            expect(page.locator("#new-grid button").first).not_to_have_text("日")
            page.locator("#new-prev").click()
            expect(page.locator("#new-grid button").first).to_have_text("日")
            page.locator("#character-stage").select_option(value="看图启蒙")
            expect(page.locator("#new-count")).to_have_text("42 字")
            page.locator("#character-search").fill("日鱼")
            expect(page.locator("#new-grid")).to_have_text("日")
            expect(page.locator("#mastered-grid")).to_have_text("鱼")
            expect(page.locator("#learning-count")).to_have_text("0 字")
            page.get_by_role("button",name="刷新识字进度").click()
            expect(page.locator("#practice-message")).to_contain_text("上次同步")
            expect(page.locator("#character-stage")).to_have_value("看图启蒙")
            expect(page.locator("#new-grid")).to_have_text("日")
            page.locator("#character-search").fill("Q")
            expect(page.locator("#character-empty")).to_be_visible()
            page.get_by_role("button",name="重置字表筛选").click()
            expect(page.locator("#new-count")).to_have_text("2,993 字")
            cards = page.locator("#practice-rows .practice-row")
            page.locator("#practice-history summary").click()
            expect(cards).to_have_count(8)
            expect(cards.first).to_contain_text("首答直接选中")
            expect(cards.first).to_contain_text("看过范字")
            page.get_by_role("button", name="已学会", exact=True).click()
            expect(cards).to_have_count(1)
            expect(cards.first).to_contain_text("鱼")
            page.get_by_role("button", name="词句", exact=True).click()
            expect(cards).to_have_count(1)
            expect(cards.first).to_contain_text("小兔")
            page.get_by_role("button", name="需要提示", exact=True).click()
            expect(cards).to_have_count(3)
            page.get_by_role("button", name="全部", exact=True).click()
            page.locator("#practice-search").fill("天外来客")
            expect(page.locator("#practice-empty")).to_be_visible()
            page.locator("#practice-search").fill("猫")
            expect(cards).to_have_count(1)
            page.locator("#practice-search").clear()
            page.reload()
            expect(cards).to_have_count(8)
            active = page.locator('.nav-item.active[aria-current="page"]')
            expect(active).to_have_text("识字进度")
            expect(page.locator("h1:visible")).to_have_text("识字进度")
            page.locator('[data-view="all"]').hover()
            highlighted = page.locator(".nav-item").evaluate_all(
                "tabs => tabs.filter(t => getComputedStyle(t).backgroundColor !== 'rgba(0, 0, 0, 0)').map(t=>t.dataset.view)")
            self.assertEqual(highlighted, ["learning"])
            page.mouse.move(1,1)
            for width in (1440, 768, 390, 320):

                page.set_viewport_size(dict(width=width, height=940))
                self.assertTrue(page.evaluate("document.documentElement.scrollWidth <= innerWidth"))
                if os.environ.get("STUDIO_TEST_SHOTS"):
                    page.screenshot(path=str(Path(os.environ["STUDIO_TEST_SHOTS"])/f"reading-{width}.png"),
                                    full_page=True)
            page.locator('[data-view="music"]').click()
            expect(active).to_have_text("音乐")
            expect(page.locator("#page-title")).to_have_text("音乐")
            expect(page.locator("#practice")).not_to_be_visible()
            page.route("**/api/learning", lambda r: r.fulfill(status=503))
            page.locator('[data-view="learning"]').click()
            expect(page.locator("#practice-message")).to_contain_text("刷新")
            expect(cards.first).not_to_be_visible()
            expect(page.locator("#mastered-grid")).to_be_empty()
            page.unroute("**/api/learning")
            (self.root / "paired").unlink()
            page.get_by_role("button",name="刷新识字进度").click()
            expect(page.locator("#practice-message")).to_contain_text("还没有配对")
            expect(page.locator("#character-board")).not_to_be_visible()
            self.assertEqual(errors, [])
            browser.close()

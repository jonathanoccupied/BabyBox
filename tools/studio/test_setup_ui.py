"""Exercise the BabyBox parent guide with local-only, synthetic fixtures."""
import os
from pathlib import Path
from urllib.parse import urlsplit
import unittest

try:
    from playwright.sync_api import expect, sync_playwright
except ImportError:
    sync_playwright = None

HERE = Path(__file__).resolve().parent
ART = HERE.parents[1] / 'components/app_hello/ui/art'


@unittest.skipUnless(sync_playwright, "Optional browser test needs Playwright")
class SetupUI(unittest.TestCase):
    def setUp(self):
        session = sync_playwright().start()
        self.addCleanup(session.stop)
        chrome = Path('/Applications/Google Chrome.app/Contents/MacOS/Google Chrome')
        browser = session.chromium.launch(headless=True, executable_path=str(chrome) if chrome.exists() else None)
        self.addCleanup(browser.close)
        self.page = browser.new_page(viewport={"width": 1360, "height": 900}, offline=True)
        self.page.set_default_timeout(3000)
        self.page.route("**/*", self.respond)
        self.errors = []
        self.page.on("pageerror", lambda e: self.errors.append(str(e)))
        self.setup = dict(ai='off', asr='off', voice='espeak', paired=False, demo=True)
        self.rows = []

    def respond(self, route):
        req = route.request
        url = urlsplit(req.url)
        self.assertEqual(url.hostname, '127.0.0.1')
        self.assertEqual(req.method, 'GET')
        name = Path(url.path).name
        if url.path == '/':
            return route.fulfill(path=HERE/'index.html', content_type="text/html; charset=utf-8")
        if name in ('setup.js', 'learning.js', 'video-trim.js', 'app.js', 'styles.css'):
            return route.fulfill(path=HERE/name)
        if url.path.startswith('/assets/') and name.endswith('.png'):
            return route.fulfill(path=ART/name, content_type='image/png')
        if url.path == '/api/setup':
            if self.setup is None:
                return route.fulfill(status=503)
            return route.fulfill(json=self.setup)
        if url.path == '/api/videos':
            return route.fulfill(json=self.rows)
        if url.path.startswith('/api/thumb/'):
            return route.fulfill(path=ART/'train.png',content_type='image/png')
        return route.fulfill(status=404)

    def check_view(self, name, widths):
        for width in widths:
            self.page.set_viewport_size({"width":width,"height":870})
            self.assertTrue(self.page.evaluate("document.documentElement.scrollWidth <= innerWidth"), width)
            if os.environ.get("STUDIO_TEST_SHOTS"):
                target = Path(os.environ["STUDIO_TEST_SHOTS"])/f"{name}-{width}.png"
                self.page.screenshot(path=str(target), full_page=True)

    def test_guide_provider_and_fail_closed(self):
        page = self.page
        page.goto("http://127.0.0.1:8027/")
        expect(page).to_have_title("BabyBox · 家长工作台")
        expect(page.locator("#mode")).to_have_text("演示模式")
        self.check_view('empty', [320,390,1360])
        page.locator("#setup-open").click()
        guide = page.locator('#setup')
        expect(guide).to_contain_text("eSpeak NG")
        expect(guide).to_contain_text("未配对")
        expect(guide).to_contain_text("隐私")
        self.check_view('guide', [1360,390,320])
        page.locator('#setup-options summary').click()
        expect(guide).to_contain_text("BABYBOX_VOICE_PRESET")
        expect(guide).to_contain_text("BABYBOX_AI_PROVIDER")
        self.check_view('guide-options',[320])
        page.keyboard.press("Escape")
        self.setup = dict(ai="ollama", voice="piper", asr="vosk", paired=True, demo=False)
        page.locator("#setup-open").click()
        for value in ("Ollama", "Piper", "Vosk", "已配对"):
            expect(guide).to_contain_text(value)
        self.setup = dict(ai='openai', voice='doubao', asr='doubao', paired=False, demo=False)
        page.locator("#setup-retry").click()
        expect(guide).to_contain_text("OpenAI")
        expect(guide).to_contain_text("语音发送给豆包")
        expect(guide).to_contain_text("文字发送给豆包")
        self.setup = dict(self.setup, ai='<img src=x>', voice='unknown')
        page.locator("#setup-retry").click()
        expect(guide).to_contain_text("暂时无法读取")
        expect(guide).not_to_contain_text("OpenAI")
        expect(guide).not_to_contain_text("unknown")
        self.setup = None
        with page.expect_response("**/api/setup"):
            page.locator("#setup-retry").click()
        expect(guide).to_contain_text("暂时无法读取")
        page.locator("#setup [data-close]").click()
        expect(page.locator('#add-asset-button')).to_be_enabled()
        self.assertEqual(self.errors, [])

    def test_local_status(self):
        self.setup = dict(ai='off', asr='off', voice='off', paired=False, demo=True)
        self.page.goto("http://127.0.0.1:8027/")
        self.page.locator("#setup-open").click()
        expect(self.page.locator("#voice-state")).to_have_text("未开启")
        expect(self.page.locator("#pair-guide")).to_contain_text("不支持设备配对")
        expect(self.page.locator("#privacy-mode")).not_to_contain_text("语音合成在本地运行")

    def test_course_preview_without_family_history(self):
        from lessons import ITEMS
        page = self.page
        names = dict.fromkeys(item["stage"] for item in ITEMS.values())
        stages = [dict(name=name, characters=''.join(c for c,v in ITEMS.items()
                       if len(c)==1 and v["stage"]==name), seen=137) for name in names]
        # Only public stage names and character lists may be shown, even on a stale response.
        report = dict(paired=False, stages=stages, items=[dict(term="秘密记录")])
        page.route("**/api/learning", lambda r: r.fulfill(json=report))
        page.goto("http://127.0.0.1:8027/#learning")
        expect(page.locator("#practice-message")).to_contain_text("还没有配对")
        preview = page.locator("#course-preview")
        expect(preview).to_be_visible()
        expect(preview.locator("details")).to_have_count(6)
        expect(preview.locator("details").first).to_contain_text("看图启蒙")
        expect(preview.locator("details").first).to_contain_text("鱼山小兔猫水日月鸟")
        expect(page.locator("#practice")).not_to_contain_text("秘密记录")
        expect(page.locator("#practice")).not_to_contain_text("137")
        expect(page.locator("#character-board")).not_to_be_visible()
        self.check_view("course", [1360,390,320])
        preview.locator("summary").last.click()
        expect(preview.locator("details").last.locator("p")).to_be_visible()
        self.check_view("expanded-course", [320])
        page.route("**/api/learning", lambda r: r.fulfill(status=503))
        page.get_by_role("button",name="刷新识字进度").click()
        expect(page.locator("#practice-message")).to_contain_text("刷新")
        expect(preview).not_to_be_visible()
        self.assertEqual(self.errors, [])

    def test_populated_and_filters(self):
        self.setup = dict(ai='qwen', voice='espeak', asr='off', paired=True, demo=False)
        peaks = "051503453592559515454535"*4
        self.rows = [
            dict(id=1,kind="video",name="小火车出发了",tags="在山间穿行",seconds=16,source=True),
            dict(id=2,kind="music",name="晚安，小熊",seconds=46,source=True,tags="睡前音乐",
                 audio=dict(peaks=peaks,format="MP3",ms=46000)),
            dict(id=3,kind="voice",name="来自妈妈的留言",tags="一起去公园",seconds=8,source=True,enabled=False,
                 audio=dict(peaks=peaks,format="WAV",ms=8000,text="今天去公园里找一找春天吧。")),
            dict(id=4,kind="image",name="周末的小旅行",tags="出游",seconds=0,source=True)]
        page=self.page
        page.goto("http://127.0.0.1:8027/")
        expect(page.locator("#gallery article")).to_have_count(4)
        expect(page.locator("#mode")).to_have_text("已配对")
        self.check_view("library",[320,390,768,1280,1440])
        page.locator('[data-filter="off"]').click()
        expect(page.locator("#gallery article")).to_have_count(1)
        page.locator('[data-view="music"]').click()
        expect(page.locator("#gallery .asset-title")).to_have_text("晚安，小熊")
        page.locator('#gallery button').first.click()
        self.check_view('editor',[390,1280])
        self.assertEqual(self.errors, [])

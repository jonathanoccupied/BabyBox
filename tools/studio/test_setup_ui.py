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

    def test_voice_lab_preview_check_save_and_lock(self):
        page = self.page
        self.setup["sound"] = dict(preset="gentle",source="default",localChat=False)
        requests = []
        def lab(route):
            req = route.request
            requests.append((req.method,req.url))
            self.assertEqual(req.headers.get("x-babybox-studio"),"1")
            if req.method=="PUT":
                self.assertEqual(req.post_data_json,dict(previous="gentle",preset="bright"))
                self.setup["sound"] = dict(preset="bright",source="saved",localChat=False)
                return route.fulfill(json=self.setup["sound"])
            if "/preview/" in req.url:
                return route.fulfill(status=503)
            self.assertTrue(req.url.endswith("/voice"))
            return route.fulfill(json=dict(state="ok",message="测试音频已生成",ms=19))
        page.route("**/api/voice/**",lab)
        page.goto("http://127.0.0.1:8027/")
        page.locator("#setup-open").click()
        expect(page.locator("#voice-selected")).to_contain_text("柔和")
        page.locator("#voice-check").click()
        expect(page.locator("#check-voice")).to_contain_text("19")
        page.locator("#voice-preset").select_option("bright")
        page.locator("#voice-preview").click()
        expect(page.locator("#voice-feedback")).to_contain_text("未能试听")
        page.locator("#voice-save").click()
        expect(page.locator("#voice-selected")).to_contain_text("明快")
        self.setup["sound"]["source"]="locked"
        self.setup["voice"]="piper"
        page.locator("#setup-retry").click()
        expect(page.locator("#voice-selected")).to_contain_text("锁定")
        expect(page.locator("#voice-save")).to_be_disabled()
        expect(page.locator("#voice-selected")).to_contain_text("超文")
        self.check_view('voice', [320,390,1360])
        self.assertEqual(len(requests),3)
        self.assertEqual(self.errors,[])

    def test_piper_speaker_and_speed_change_independently(self):
        page=self.page
        self.setup["voice"]="piper"
        sound=dict(preset="gentle",source="default",localChat=False,speaker="chaowen",
                   speakers=[dict(id="chaowen",name="超文"),dict(id="lab-2",name="样本乙")])
        self.setup["sound"]=sound
        def lab(route):
            req=route.request
            if req.method=="POST":
                self.assertTrue(req.url.endswith("/preview/gentle/ducks/lab-2"))
                return route.fulfill(status=503)
            self.assertEqual(req.method,"PUT")
            self.assertEqual(req.post_data_json,dict(previous="gentle",preset="calm",
                           previousSpeaker="chaowen",speaker="lab-2"))
            self.setup["sound"]=dict(sound,speaker="lab-2",preset="calm",source="saved")
            return route.fulfill(json=self.setup["sound"])
        page.route("**/api/voice/**",lab)
        page.goto("http://127.0.0.1:8027/")
        page.locator("#setup-open").click()
        page.locator("#voice-speaker").select_option("lab-2")
        page.locator("#voice-preview").click()
        expect(page.locator("#voice-feedback")).to_contain_text("未能试听")
        page.locator("#voice-preset").select_option("calm")
        page.locator("#voice-save").click()
        expect(page.locator("#voice-selected")).to_contain_text("样本乙")
        expect(page.locator("#voice-selected")).to_contain_text("沉稳")
        self.setup.update(voice="doubao",asr="doubao",sound=dict(source="external",preset=None,localChat=False,
                         cloudPreviews=False,cloudMessages=False))
        page.locator("#setup-retry").click()
        expect(page.locator("#voice-picker")).to_be_hidden()
        expect(page.locator("#privacy-mode")).to_contain_text("整句")
        expect(page.locator("#privacy-mode")).to_contain_text("费用")
        expect(page.locator("#voice-check")).to_be_disabled()
        self.assertEqual(self.errors,[])

    def test_recording_consent_is_explicit(self):
        self.setup = dict(ai="off", voice="piper", asr="vosk", paired=True, demo=False)
        state = dict(paired=True,enabled=False,revision="initial")
        def choice(route):
            req = route.request
            if req.method == "PUT":
                self.assertEqual(req.headers.get("x-babybox-studio"),"1")
                self.assertEqual(req.post_data_json["revision"],state["revision"])
                state.update(enabled=req.post_data_json["enabled"],revision="new")
            return route.fulfill(json=state)
        page = self.page
        page.route("**/api/recording-backup",choice)
        page.goto("http://127.0.0.1:8027/")
        page.locator("#setup-open").click()
        change = page.locator("#backup-change")
        expect(change).to_have_text("开启留言备份")
        page.once("dialog",lambda d:d.dismiss())
        change.click()
        self.assertFalse(state["enabled"])
        page.once("dialog",lambda d:d.accept())
        change.click()
        expect(change).to_have_text("停止留言备份")
        change.click()
        expect(change).to_have_text("开启留言备份")
        self.assertFalse(state["enabled"])
        self.assertEqual(self.errors, [])

    def test_recording_backup_can_be_stopped_with_corrupt_voice_settings(self):
        page = self.page
        # A malformed .voice-preset-piper raises ValueError in speech.settings().
        # The server then returns HTTP 400 instead of a usable setup payload.
        page.route("**/api/setup", lambda route: route.fulfill(status=400))
        changes = []

        def backup(route):
            req = route.request
            if req.method == "PUT":
                self.assertEqual(req.headers.get("x-babybox-studio"), "1")
                changes.append(req.post_data_json)
            return route.fulfill(json=dict(paired=True, enabled=not changes,
                                           revision="stopped" if changes else "running"))

        page.route("**/api/recording-backup", backup)
        page.goto("http://127.0.0.1:8027/")
        page.locator("#setup-open").click()
        expect(page.locator("#setup-error")).to_contain_text("暂时无法读取")
        expect(page.locator("#voice-lab")).to_be_hidden()
        change = page.locator("#backup-change")
        expect(change).to_be_visible()
        expect(change).to_have_text("停止留言备份")
        change.click()
        expect(page.locator("#backup-status")).to_contain_text("未开启")
        self.assertEqual(changes, [dict(revision="running", enabled=False)])
        page.locator("#setup-retry").click()
        expect(change).to_have_text("开启留言备份")
        expect(page.locator("#setup-error")).to_be_visible()
        self.assertEqual(self.errors, [])

    def test_backup_uses_its_own_pairing_status_after_refresh(self):
        page = self.page
        self.setup = dict(ai="off", voice="piper", asr="vosk", paired=True, demo=False)
        choice = dict(paired=True, enabled=True, revision="running")
        page.route("**/api/recording-backup", lambda route: route.fulfill(json=choice))
        page.goto("http://127.0.0.1:8027/")
        page.locator("#setup-open").click()
        expect(page.locator("#backup-change")).to_have_text("停止留言备份")
        choice = dict(paired=False, enabled=False, revision=None)
        with page.expect_response("**/api/recording-backup"):
            page.locator("#setup-retry").click()
        expect(page.locator("#recording-backup")).to_be_hidden()
        expect(page.locator("#backup-change")).to_be_disabled()
        self.assertEqual(self.errors, [])

    def test_local_status(self):
        self.setup = dict(ai='off', asr='off', voice='off', paired=False, demo=True)
        self.page.goto("http://127.0.0.1:8027/")
        self.page.locator("#setup-open").click()
        expect(self.page.locator("#voice-state")).to_have_text("未开启")
        expect(self.page.locator("#pair-guide")).to_contain_text("不支持设备配对")
        expect(self.page.locator("#recording-backup")).to_be_hidden()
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

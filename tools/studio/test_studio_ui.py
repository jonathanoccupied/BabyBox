"""Local browser checks with Chrome, Playwright and an ephemeral loopback TLS server."""
from pathlib import Path
import json
import wave
import io
import unittest
from urllib.parse import parse_qs, urlsplit

try:
    from playwright.sync_api import expect, sync_playwright
except ImportError:
    sync_playwright = None


HTML = Path(__file__).with_name("index.html")


@unittest.skipUnless(sync_playwright, "Optional browser test needs Playwright")
class LibraryPageTest(unittest.TestCase):
    def test_image_upload_preview_and_pause(self):
        import ssl
        import subprocess
        import tempfile
        import threading
        from unittest.mock import patch
        import server
        from test_images import picture

        with tempfile.TemporaryDirectory() as temp, patch("server.shutil.disk_usage") as usage, \
                sync_playwright() as browser:
            usage.return_value.free = 50 * 1024 ** 3
            root = Path(temp)
            (root / "parent").write_text("fixture")
            http = server.HTTP(("127.0.0.1", 0), server.Handler)
            self.addCleanup(http.server_close)
            http.is_toy = False
            http.app = server.Application(root, server.Catalog(root), None)
            http.host = "127.0.0.1:" + str(http.server_port)
            subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                            "-subj", "/CN=127.0.0.1", "-keyout", "tls.key", "-out", "tls.crt"],
                           cwd=root, stderr=subprocess.DEVNULL, check=True, timeout=10)
            http.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            http.tls.load_cert_chain(root / "tls.crt", root / "tls.key")
            threading.Thread(target=http.serve_forever, daemon=True).start()
            self.addCleanup(http.shutdown)
            chrome = Path("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
            app = browser.chromium.launch(headless=True, executable_path=str(chrome) if chrome.exists() else None)
            tab = app.new_page(viewport={"width": 320, "height": 812},
                               ignore_https_errors=True,
                               http_credentials={"username": "parent", "password": "fixture"})
            tab.set_default_timeout(5000)
            def fixture(route):
                if urlsplit(route.request.url).netloc != http.host:
                    return route.abort()
                route.continue_()
            tab.route("**/*", fixture)
            tab.goto("https://" + http.host + "/")
            tab.locator('[data-view="image"]').click()
            self.assertTrue(tab.evaluate("document.documentElement.scrollWidth <= innerWidth"))
            tab.locator("#picker").set_input_files(
                {"name": "小草.png", "mimeType": "image/png", "buffer": picture()})
            self.assertEqual(tab.locator("#batch select").input_value(), "image")
            self.assertFalse(tab.locator("#cut").is_visible())
            tab.locator("#queue .small-button").click()
            expect(tab.locator("#photo img")).to_have_js_property("naturalWidth", 700)
            expect(tab.locator("#photo img")).to_have_class("original")
            tab.locator("#photo-toggle").click()
            expect(tab.locator("#photo img")).not_to_have_class("original")
            tab.locator("#photo [data-close]").first.click()
            with tab.expect_response(lambda r: r.request.method == "PUT") as received:
                tab.locator("#send").click()
            self.assertEqual(received.value.status, 200)
            tab.locator("#batch").wait_for(state="hidden")
            tab.locator('[data-view="image"]').click()
            self.assertEqual(tab.locator("#gallery .asset-title").inner_text(), "小草")
            self.assertEqual(tab.locator("#gallery .asset-duration").count(), 0)
            tab.locator("#gallery img").click()
            expect(tab.locator("#photo img")).to_have_js_property("naturalWidth", 700)
            expect(tab.locator("#photo img")).to_have_class("original")
            tab.locator("#photo-toggle").click()
            expect(tab.locator("#photo img")).not_to_have_class("original")
            tab.locator("#photo [data-close]").first.click()
            tab.locator("#gallery button").first.click()
            self.assertFalse(tab.locator("#edit-cut").is_visible())
            tab.locator("#enabled").uncheck()
            tab.locator("#edit button[type=submit]").click()
            tab.locator("#edit").wait_for(state="hidden")
            self.assertEqual(http.app.library.sync_snapshot(images=True), [])
            text = '<img src=x onerror="window.unsafe=true">'
            db = http.app.library
            db.save_recording("f"*32,b"\0\x30"*16000,0)
            with tab.expect_response(lambda r: r.url.endswith("/api/videos")):
                tab.locator("#refresh-button").click()
            tab.locator('[data-view="voice"]').click()
            expect(tab.locator("#gallery .asset-glyph")).to_be_visible()
            db.audio.prepare()
            with patch("voice.recognize",return_value=text):
                db.audio.transcribe()
            expect(tab.locator(".asset-transcript")).to_have_text(text,timeout=6000)
            expect(tab.locator(".asset-wave")).to_have_count(1)
            expect(tab.locator(".asset-badge")).to_contain_text("WAV")
            expect(tab.locator(".asset-duration")).to_have_text("00:01")
            self.assertFalse(tab.evaluate("Boolean(window.unsafe)"))
            tab.locator("#gallery .asset-cover").click()
            expect(tab.locator("#preview-audio")).to_have_js_property("paused", False)
            expect(tab.locator("#gallery [data-play]")).to_have_text("暂停")
            self.assertTrue(tab.evaluate("document.documentElement.scrollWidth <= innerWidth"))
            self.assertFalse(http.app.library.sync_snapshot(images=True))
            expect(tab.locator("#gallery [data-play]")).to_have_text("播放")
            tab.locator("#gallery button").first.click()
            expect(tab.locator("#edit-cut")).not_to_be_visible()
            tab.locator("#edit [data-close]").first.click()
            app.close()

    def test_upload_edit_and_filter(self):
        clips = [{"id": 1, "name": "森林里的火车", "tags": "动车", "seconds": 73}]
        attempts = []
        cuts = []
        local = io.BytesIO()
        with wave.open(local, 'wb') as wavefile:
            wavefile.setparams((1, 2, 16000, 0, "NONE", "NONE"))
            wavefile.writeframes(bytes(128000))
        audio = local.getvalue()
        movie = HTML.parents[2] / "tools/library/fixtures/train.mp4"
        with sync_playwright() as browser:
            chrome = Path("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
            app = browser.chromium.launch(headless=True,
                args=["--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream"],
                executable_path=str(chrome) if chrome.exists() else None)
            tab = app.new_page(viewport={"width": 1280, "height": 900}, offline=True)
            tab.set_default_timeout(3000)

            def respond(route):
                request = route.request
                url = urlsplit(request.url)
                self.assertEqual(url.hostname, "127.0.0.1")
                if url.path == "/":
                    return route.fulfill(content_type="text/html; charset=utf-8", body=HTML.read_text())
                if url.path in {"/styles.css", "/app.js", "/learning.js", "/video-trim.js"}:
                    return route.fulfill(content_type="text/css" if url.path.endswith(".css") else "text/javascript",
                                         body=(HTML.parent / url.path[1:]).read_text())
                if url.path.startswith("/api/source/"):
                    if url.path == "/api/source/2":
                        return route.fulfill(content_type="video/mp4", body=movie.read_bytes())
                    if "range" in request.headers:
                        start = int(request.headers["range"].removeprefix("bytes=").split("-")[0])
                        return route.fulfill(status=206, content_type="audio/wav", body=audio[start:],
                            headers={"Accept-Ranges":"bytes", "Content-Range":f"bytes {start}-{len(audio)-1}/{len(audio)}"})
                    return route.fulfill(content_type="audio/wav", body=audio)
                if url.path.startswith("/api/thumb/"):
                    return route.fulfill(status=200, content_type="image/svg+xml", body=(
                        '<svg xmlns="http://www.w3.org/2000/svg" width="320" height="240">'
                        '<rect width="320" height="240" fill="lightblue"/></svg>'))
                if request.method in {"PUT", "POST", "PATCH"}:
                    self.assertEqual(request.headers.get("x-babybox-studio"), "1")
                if request.method == "PUT":
                    if len(attempts) < 3:
                        self.assertEqual(request.post_data_buffer, b"demo-file")
                    else:
                        self.assertTrue(request.post_data_buffer.startswith(b'RIFF'))
                    args = parse_qs(url.query, keep_blank_values=True)
                    attempts.append(args["name"][0])
                    if len(attempts) == 2:
                        return route.fulfill(status=413, json={"error": "too large"})
                    if len(attempts) > 3:
                        cuts.append(args)
                    clips.append(dict(id=len(clips) + 1, name=args["name"][0], tags=args["tags"][0], seconds=4,
                                      source=True, start=0, duration=4, kind=args["kind"][0]))
                    return route.fulfill(json=clips[-1])
                if request.method == "POST":
                    self.assertEqual(url.path, "/api/clip/2")
                    data = json.loads(request.post_data)
                    cuts.append(data)
                    clips.append(dict(id=len(clips) + 1, **data, seconds=data["end"]-data["start"], source=True))
                    return route.fulfill(json=clips[-1])
                if request.method == "PATCH":
                    entry = next(row for row in clips if row["id"] == int(url.path.split("/")[-1]))
                    entry.update(json.loads(request.post_data))
                    return route.fulfill(json=entry)
                if url.path == "/api/videos":
                    return route.fulfill(json=clips)
                return route.fulfill(status=404)

            tab.route("**/*", respond)
            tab.goto("http://127.0.0.1:8027/")
            tab.locator("#gallery article").first.wait_for()
            tab.locator("input[type=file]").set_input_files([
                {"name": title + ".mp4", "mimeType": "video/mp4", "buffer": b"demo-file"}
                for title in ["挖掘机", "大象"]])
            tab.locator("#batch input[name=tags]").first.fill("大铲车、挖挖机")
            tab.locator("#send").click()
            tab.get_by_text("重试未完成的文件").click()
            tab.locator("#gallery article").nth(2).wait_for()
            self.assertEqual(attempts, ["挖掘机", "大象", "大象"])
            self.assertEqual(len(clips), 3)
            tab.locator("#query").fill("大铲车")
            self.assertEqual(tab.locator("#gallery article").count(), 1)
            tab.locator("#gallery button").first.click()
            tab.locator("#enabled").uncheck()
            injection = '<img src=x onerror="window.unsafe=true">'
            tab.locator("#edit input[name=name]").fill(injection)
            tab.locator("#edit button[type=submit]").click()
            tab.locator("#edit").wait_for(state="hidden")
            self.assertIn("暂停点播",tab.locator("#gallery").inner_text())
            self.assertIn(injection, tab.locator("#gallery").inner_text())
            self.assertFalse(tab.evaluate("Boolean(window.unsafe)"))
            tab.locator("#query").fill("动车")
            tab.locator("#gallery button").first.click()
            clips[0]["enabled"] = False  # A second parent has just paused the title.
            tab.locator("#edit input[name=name]").fill("列车")
            tab.locator("#edit button[type=submit]").click()
            tab.locator("#edit").wait_for(state="hidden")
            self.assertFalse(clips[0]["enabled"])
            self.assertIn("暂停点播",tab.locator("#gallery").inner_text())
            tab.locator("#query").fill("")
            for w in (320, 390, 850, 1280):
                tab.set_viewport_size({"width": w, "height": 840})
                self.assertTrue(tab.evaluate("document.documentElement.scrollWidth <= innerWidth"))
            tab.locator("input[type=file]").first.set_input_files(
                {"name": "小鸟.wav", "mimeType": "audio/wav", "buffer": audio})
            expect(tab.locator("#cut")).not_to_be_visible()
            expect(tab.locator("#queue [data-play]")).to_have_text("播放")
            tab.locator("#queue [data-play]").click()
            tab.wait_for_function("document.querySelector('#preview-audio').currentTime > 0")
            tab.locator("#send").click()
            tab.locator("#batch").wait_for(state="hidden")
            self.assertEqual(cuts[0]["kind"], ["music"])
            self.assertNotIn("start", cuts[0])
            self.assertNotIn("end", cuts[0])
            player = tab.locator("#preview-audio")
            self.assertIsNone(player.get_attribute("src"))
            expect(player).to_have_js_property("paused", True)
            tab.locator('[data-view="music"]').click()
            self.assertEqual(tab.locator("#gallery article").count(), 1)
            expect(tab.locator("#gallery [data-cut]")).to_have_count(0)
            tab.locator("#gallery [data-play]").click()
            tab.wait_for_function("document.querySelector('#preview-audio').currentTime > 0")
            tab.locator("#gallery .asset-cover").click()
            expect(player).to_have_js_property("paused", True)
            slider = tab.locator("#gallery input[type=range]")
            slider.press("Home")
            slider.press("ArrowRight")
            self.assertGreater(float(slider.input_value()), 0)
            for width in (320, 390, 721, 768, 1101, 1280):
                tab.set_viewport_size({"width": width, "height": 840})
                self.assertTrue(tab.locator("#gallery .asset-actions").evaluate(
                    "el => el.querySelector('output').getBoundingClientRect().right <= el.getBoundingClientRect().right + 1"), width)
            tab.locator("#gallery button").first.click()
            expect(tab.locator("#edit-cut")).not_to_be_visible()
            tab.locator("#edit [data-close]").first.click()

            # Existing audio excerpts start and end at their old bounds.
            clips.append(dict(id=5, kind="music", source=True, name="片段", tags="",
                              start=1.25, end=2.5, duration=4, seconds=1.25))
            tab.locator("#refresh-button").click()
            plays = tab.locator("#gallery [data-play]")
            expect(plays).to_have_count(2)
            plays.first.click()
            tab.wait_for_function("document.querySelector('#preview-audio').currentTime > 0")
            player.evaluate("""audio => {
                Object.defineProperty(audio, 'error', {value: {code: 2}, configurable:true});
                audio.dispatchEvent(new Event('error'));
                delete audio.error;
            }""")
            self.assertIsNone(player.get_attribute("src"))
            expect(tab.locator("#toast-region")).to_contain_text("无法播放")
            plays.first.click()
            plays.last.click()
            expect(plays.first).to_have_text("播放")
            expect(plays.last).to_have_text("暂停")
            tab.wait_for_function("document.querySelector('#preview-audio').currentTime >= 1.25")
            self.assertAlmostEqual(float(tab.locator("#gallery input[type=range]:visible").get_attribute("max")), 1.25)
            expect(plays.last).to_have_text("播放",timeout=2500)
            expect(player).to_have_js_property("paused", True)
            self.assertLessEqual(player.evaluate("audio => audio.currentTime"), 2.55)
            tab.locator('[data-view="video"]').click()
            tab.locator('#gallery [data-cut="2"]').click()
            tab.wait_for_function("document.querySelector('#trim-video').videoWidth > 0")
            tab.locator("#trim-start").fill("0.5")
            tab.locator("#trim-end").fill("2.5")
            tab.locator("#trim-apply").click()
            tab.locator("#cut").wait_for(state="hidden")
            self.assertEqual(cuts[-1]["start"], .5)
            self.assertEqual(cuts[-1]["end"], 2.5)
            self.assertEqual(len(clips), 6)
            self.assertEqual(cuts[-1]["kind"], "video")
            tab.locator("#quick-add-voice-button").click()
            tab.get_by_text("停止录音", exact=True).wait_for()
            tab.wait_for_timeout(800)
            tab.get_by_text("停止录音", exact=True).click()
            expect(tab.locator("#queue [data-play]")).to_be_visible()
            expect(tab.locator("#cut")).not_to_be_visible()
            tab.locator("#send").click()
            tab.locator("#batch").wait_for(state="hidden")
            self.assertEqual(clips[-1]["kind"], "voice")
            self.assertNotIn("start", cuts[-1])
            self.assertNotIn("end", cuts[-1])
            tab.locator("#picker").set_input_files(movie)
            tab.wait_for_function("document.querySelector('#trim-video').videoWidth > 0")
            bar = tab.locator(".trim-track").bounding_box()
            for edge, target in [("start", .25), ("end", .75)]:
                box = tab.locator("#trim-handle-" + edge).bounding_box()
                tab.mouse.move(box["x"] + box["width"]/2, box["y"] + box["height"]/2)
                tab.mouse.down()
                tab.mouse.move(bar["x"] + target*bar["width"], bar["y"] + bar["height"]/2)
                tab.mouse.up()
                self.assertAlmostEqual(float(tab.locator("#trim-" + edge).input_value()), 9*target, delta=.1)
            tab.locator("#trim-start").fill("1")
            tab.locator("#trim-end").fill("4")
            tab.locator("#trim-end").blur()
            bar = tab.locator(".trim-track").bounding_box()
            y = bar["y"] + 6
            tab.mouse.move(bar["x"] + bar["width"] * 2/9, y)
            tab.mouse.down()
            tab.mouse.move(bar["x"] + bar["width"] * 3/9, y)
            tab.mouse.up()
            self.assertAlmostEqual(float(tab.locator("#trim-start").input_value()), 2, delta=.1)
            self.assertAlmostEqual(float(tab.locator("#trim-end").input_value()), 5, delta=.1)
            tab.locator("#trim-play-toggle").click()
            tab.wait_for_function("document.querySelector('#trim-video').currentTime > 2.2")
            tab.locator("#trim-apply").click()
            self.assertEqual(tab.locator("#batch select").input_value(), "video")
            tab.locator("#batch button[data-close]").first.click()
            tab.locator('[data-view="voice"]').click()
            tab.route("**/api/source/*", lambda r: r.fulfill(status=404))
            tab.locator("#gallery [data-play]").click()
            expect(tab.locator("#toast-region")).to_contain_text("无法播放")
            expect(tab.locator("#gallery [data-play]")).to_have_text("播放")
            self.assertIsNone(player.get_attribute("src"))
            app.close()


if __name__ == "__main__":
    unittest.main()

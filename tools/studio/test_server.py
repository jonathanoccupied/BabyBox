from contextlib import closing
import base64
import hashlib
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
import wave
from http.client import HTTPConnection
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import Mock, patch
import server
from test_images import picture


class Endpoints(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.catalog = server.Catalog(self.root)
        # CI may have less free space than the NAS reserve. The low-space
        # test overrides this fixture and still exercises the production guard.
        usage = patch("server.shutil.disk_usage")
        usage.start().return_value.free = 50 * 1024 ** 3
        self.addCleanup(usage.stop)
        self.key = '02'*32
        (self.root/'paired').write_text(hashlib.sha256(bytes.fromhex(self.key)).hexdigest())
        (self.root/'parent').write_text('fixture')
        self.toy = {'X-Toy-Key':self.key}
        self.parent = {'Authorization':'Basic '+base64.b64encode(b'parent:fixture').decode(),
                       'X-BabyBox-Studio':'1'}
        self.decision = Mock()
        self.decision.decide.return_value = (2,17)
        self.app = server.Application(self.root,self.catalog,self.decision)
        self.http = server.HTTP(('127.0.0.1',0),server.Handler)
        self.http.app = self.app
        self.http.is_toy = False
        self.addr = self.http.server_address
        self.http.host = '127.0.0.1:'+str(self.addr[1])
        threading.Thread(target=self.http.serve_forever,daemon=True).start()
        self.addCleanup(self.http.server_close)
        self.addCleanup(self.http.shutdown)

    def call(self, method, path, headers=None, data=None, status=200):
        http = HTTPConnection(*self.addr,timeout=10)
        http.request(method,path,headers=headers or {},body=data)
        res = http.getresponse()
        result = res.read()
        http.close()
        self.assertEqual(res.status,status)
        return result

    recording = "/recordings/" + "d9" * 16

    def test_local_demo_does_not_advertise_device_services(self):
        self.http.local_only = True
        self.call("GET", "/api/setup", status=401)
        status = json.loads(self.call("GET", "/api/setup", self.parent))
        self.assertEqual(status, dict(voice="off", asr="off", ai="off", paired=False, demo=True))
        self.call("GET", "/sync", self.parent, status=404)

    def test_setup_safe_and_speech(self):
        self.call("GET", "/api/setup", status=401)
        status = json.loads(self.call("GET", "/api/setup", self.parent))
        self.assertEqual(set(status), {"paired","demo","voice","ai","asr","sound"})
        self.assertTrue(status["paired"])
        self.assertEqual(status["ai"], "off")
        self.assertTrue(self.call("GET", "/assets/cub.png", self.parent).startswith(b"\x89PNG"))
        self.call("GET", "/assets/../voice.py", self.parent, status=404)
        self.http.is_toy=True
        headers = {**self.toy, "Content-Type":"application/json"}
        self.call("POST","/speak",{},b'{}',403)
        self.call("POST","/speak",headers,b'{}',415)
        self.call("POST","/speak",headers,b'{"text":"A","text":"B"}',415)
        self.call("POST","/speak",headers,b'{"text":"123","key":"abc"}',415)
        self.call("POST","/speak",headers,b'X'*1025,413)
        body=b"Hello"
        headers={**self.toy, "Content-Type":"text/plain"}
        self.call("POST","/speak",headers,b"bad\x00",400)
        with patch("server.tts.synthesize",return_value=b"\x00\x01"*32) as call:
            self.assertEqual(self.call("POST","/speak",headers,body),b"\x00\x01"*32)
            call.assert_called_once_with("Hello")
        with patch("server.tts.synthesize",return_value=b"x"):
            self.call("POST","/speak",headers,body,503)
        with patch("server.tts.synthesize",side_effect=RuntimeError):
            self.call("POST","/speak",headers,body,503)

    def test_parent_voice_lab_rejects_untrusted_input_and_never_pairs(self):
        (self.root/"paired").unlink()
        check="/api/voice/check/"
        preview="/api/voice/preview/bright"
        save="/api/voice/preset"
        self.call("POST",check+"asr",status=401)
        self.call("POST",check+"asr",{"Authorization":self.parent["Authorization"]},status=403)
        self.call("POST",preview,{**self.parent,"Origin":"https://example.com"},status=403)
        self.call("POST",preview,self.parent,b"arbitrary prompt",400)
        self.call("POST",preview+"?text=abc",self.parent,status=400)
        self.call("POST",preview+"/unsafe",self.parent,status=404)
        self.call("POST",check+"unknown",self.parent,status=404)
        self.call("PUT",save,self.parent,b"{}",415)
        headers={**self.parent,"Content-Type":"application/json"}
        for data in (b"{}",b"[]",b'{"preset":"bright","previous":"gentle","fake":1}',
                     b'{"preset":"bright","previous":"gentle","preset":"calm"}'):
            self.call("PUT",save,headers,data,400)
        self.call("PUT",save,headers,b"1"*300,413)
        self.assertEqual(json.loads(self.call("POST",check+"ai",self.parent))["state"],"off")
        self.assertEqual(json.loads(self.call("POST",check+"asr",self.parent))["state"],"off")
        with patch("tts.synthesize",return_value=b"ab"*12000):
            res=self.call("POST",preview,self.parent)
            with wave.open(BytesIO(res)) as wav:
                self.assertEqual(wav.getframerate(),16000)
            self.assertEqual(json.loads(self.call("POST",check+"voice",self.parent))["state"],"ok")
            payload=b'{"preset":"bright","previous":"gentle"}'
            result=json.loads(self.call("PUT",save,headers,payload))
            self.assertEqual(result["preset"],"bright")
            self.call("PUT",save,headers,payload,409)
            config=json.loads(self.call("GET","/api/setup",self.parent))
            self.assertFalse(config["paired"])
            self.assertEqual(config["sound"]["preset"],"bright")
        self.http.local_only=True
        self.call("POST",preview,self.parent,status=404)
        self.http.local_only=False
        (self.root/'paired').write_text(hashlib.sha256(bytes.fromhex(self.key)).hexdigest())
        self.http.is_toy=True
        self.call("POST",preview,self.toy,status=404)

    def test_speech_device_request_boundary(self):
        self.http.is_toy=True
        headers={**self.toy,"Content-Type":"text/plain"}
        with patch("tts.synthesize",return_value=b"ab"*100) as synth:
            for n,code in ((59,200),(60,200),(61,400),(85,400),(86,413)):
                self.call("POST","/speak",headers,("鱼"*n).encode(),code)
            for n,code in ((255,400),(256,400),(257,413)):
                self.call("POST","/speak",headers,b"a"*n,code)
            self.assertEqual(synth.call_count,2)

    def post_recording(self, pcm, status=200, path=None):
        headers = {**self.toy, "Content-Type": "application/octet-stream"}
        response = self.call("POST", path or self.recording, headers, pcm, status)
        if status == 200:
            self.assertEqual(response, b'{"saved":true}')

    def allow_backup(self):
        self.http.is_toy = False
        url = '/api/recording-backup'
        before = json.loads(self.call("GET", url, self.parent))
        headers = {**self.parent,"Content-Type":"application/json"}
        payload = json.dumps(dict(revision=before["revision"],enabled=True))
        after = json.loads(self.call("PUT", url, headers, payload))
        self.assertTrue(after["enabled"])
        self.http.is_toy = True
        return before, after

    def test_backup_durability_and_failed_writes(self):
        policy = self.app.recording_policy
        owner = self.app.pairing()
        choice = dict(enabled=True,revision=policy.status(owner)["revision"])
        with patch("recording_policy.os.fsync",side_effect=OSError("disk full")):
            with self.assertRaises(OSError):
                policy.save(owner,choice)
        self.assertFalse(policy.status(owner)["enabled"])
        with patch("recording_policy.os.fsync") as sync:
            allowed = policy.save(owner,choice)
            self.assertEqual(sync.call_count,2 if hasattr(server.os,"O_DIRECTORY") else 1)
        policy.save(owner,dict(enabled=False,revision=allowed["revision"]))
        reloaded = server.Application(self.root,self.catalog,None)
        self.assertFalse(reloaded.recording_policy.status(owner)["enabled"])

    def test_private_recording_choice_before_transfer(self):
        url = "/api/recording-backup"
        policy = "/recordings/permission"
        self.http.is_toy = True
        self.assertEqual(self.call("GET", policy, self.toy),b"deny")
        self.post_recording(b"aa",403)
        before, after = self.allow_backup()
        self.assertFalse(before["enabled"])
        self.assertEqual(self.call("GET",policy,self.toy),b"allow")
        self.app = server.Application(self.root,self.catalog,None)
        self.http.app = self.app
        self.assertEqual(self.call("GET",policy,self.toy),b"allow")
        self.http.is_toy = False
        headers = {**self.parent,"Content-Type":"application/json"}
        choice = json.loads(self.call("GET",url,self.parent))
        bad = json.dumps(dict(revision=choice["revision"],enabled="false"))
        self.call("PUT",url,headers,bad,400)
        body = json.dumps(dict(revision=choice["revision"],enabled=False))
        self.call("PUT",url,{**headers,"Origin":"https://elsewhere.invalid"},body,403)
        self.call("PUT",url,headers,body)
        self.call("PUT",url,headers,body,409)
        self.http.is_toy = True
        self.post_recording(b"aa",403)
        self.assertEqual(self.catalog.manage(),[])
        self.allow_backup()
        other = "07"*32
        (self.root/"paired").write_text(hashlib.sha256(bytes.fromhex(other)).hexdigest())
        self.assertEqual(self.call("GET",policy,{"X-Toy-Key":other}),b"deny")

    def test_recording_private_exact_audio_and_idempotent(self):
        self.allow_backup()
        self.app.intent = None  # media-only server
        pcm = b"\x25\xff\x01\x00" * 160000  # exactly 20 seconds
        self.post_recording(pcm)
        self.assertEqual(self.call("GET", "/sync", self.toy), b"[]")
        self.call("GET", "/play/1", self.toy, status=404)
        self.http.is_toy = False
        item, = json.loads(self.call("GET", "/api/videos", self.parent))
        self.assertEqual((item["kind"], item["enabled"], item["duration"]), ("voice", 0, 20))
        self.assertTrue(item["source"])
        source = self.call("GET", "/api/source/1", self.parent)
        with wave.open(BytesIO(source)) as sound:
            self.assertEqual((sound.getnchannels(), sound.getsampwidth(), sound.getframerate()), (1, 2, 16000))
            self.assertEqual(sound.readframes(sound.getnframes()), pcm)
        self.catalog.update(1, "parent edited", "tag", True)
        self.http.is_toy = True
        self.post_recording(pcm)
        self.post_recording(b"zz", 409)
        self.assertEqual(len(list(self.root.glob("*.source"))), 1)
        row, = self.catalog.sync_snapshot()
        self.assertEqual((row["name"], row["kind"]), ("parent edited", 4))
        packet = self.call("GET", "/play/1", self.toy)
        self.assertEqual(packet[4:3204], pcm[:3200])

    def test_recording_tiny_concurrent_retry_and_distinct_ids(self):
        self.allow_backup()
        self.http.is_toy = True
        pcm = b"\x18\xf4"
        with ThreadPoolExecutor(max_workers=5) as pool:
            list(pool.map(self.post_recording, [pcm] * 5))
        self.assertEqual(len(self.catalog.manage()), 1)
        self.post_recording(pcm, path="/recordings/" + "a" * 32)
        self.assertEqual(len(self.catalog.manage()), 2)
        self.assertEqual(len(list(self.root.glob("*.source"))), 1)
        path, mime = self.catalog.source(1)
        self.assertEqual(mime, "audio/wav")
        with wave.open(str(path)) as sound:
            self.assertEqual(sound.readframes(1000), pcm)
        self.catalog.update(1, "test", "", True)
        self.assertEqual(self.catalog.stream(1).read_bytes()[4:3204], pcm.ljust(3200, b"\0"))

    def test_audio_cards_and_private_recordings(self):
        key = self.recording.split("/")[-1]
        pcm = b"\0\x40" * 1920
        self.catalog.save_recording(key,pcm,0)  # no proven owner on old server
        path = self.recording + "/info"
        self.call("GET",path,self.parent,status=404)
        self.http.is_toy = True
        self.call("GET",path,status=403)
        self.call("GET",path,self.toy,status=404)
        self.allow_backup()
        self.post_recording(b"zz",409)
        self.call("GET",path,self.toy,status=404)
        self.post_recording(pcm)
        result = self.call("GET",path,self.toy)
        self.assertEqual(json.loads(result), dict(ms=120,format="WAV",peaks="80"*48,text=""))
        self.assertLessEqual(len(result),500)
        self.assertEqual(len(self.catalog.manage()),1)
        self.call("GET",path+"?x",self.toy,status=404)
        self.catalog.update(1,"家长开放","",True)
        row, = self.catalog.sync_snapshot()
        item = "/audio/1/" + row["asset"]
        self.call("GET",item[:-3],self.toy,status=404)
        self.call("GET","/audio/2/"+row["asset"],self.toy,status=404)
        self.assertEqual(self.call("GET",item,self.toy),result)
        v2 = {**self.toy, "X-Toy-Audio":"2"}
        self.assertEqual(json.loads(self.call("GET",item,v2)),{**json.loads(result),"done":False})
        self.catalog.revoke(1)
        self.call("GET",item,v2,status=404)
        self.call("GET",item,self.toy,status=404)
        self.assertEqual(self.call("GET",path,self.toy),result)
        with patch.object(self.app,"paired",side_effect=[True,False]):
            self.call("GET",path,self.toy,status=403)
        self.toy = {"X-Toy-Key":"ef"*32}
        (self.root/"paired").write_text(hashlib.sha256(bytes.fromhex("ef"*32)).hexdigest())
        self.call("GET",path,self.toy,status=404)
        self.call("GET",path,{**self.toy,"X-Toy-Audio":"2"},status=404)
        self.post_recording(pcm,403)
        self.allow_backup()
        self.post_recording(pcm,409)
        self.call("GET",path,self.toy,status=404)

    @patch("server.voice.recognize",return_value="私密预览")
    def test_transcript_only_in_parent_cards_and_owner_endpoint(self, recognize):
        self.allow_backup()
        self.post_recording(b"\0\x50" * 3200)
        v2 = {**self.toy, "X-Toy-Audio":"2"}
        path = self.recording + "/info"
        self.catalog.audio.prepare()
        self.assertIs(json.loads(self.call("GET",path,v2))["done"],False)
        self.catalog.audio.transcribe()
        recognize.assert_called_once()
        body = self.call("GET", self.recording+"/info",self.toy)
        self.assertIn("私密预览".encode(),body)
        self.assertNotIn("done",json.loads(body))
        for _ in range(3):
            self.assertEqual(json.loads(self.call("GET",path,v2)), {**json.loads(body),"done":True})
        recognize.assert_called_once()
        self.assertEqual(self.call("GET","/sync",self.toy),b"[]")
        self.http.is_toy = False
        item, = json.loads(self.call("GET","/api/videos",self.parent))
        self.assertEqual(item["audio"]["text"],"私密预览")

    def test_recording_permissions_validation_and_quota(self):
        self.call("POST", self.recording, self.parent, b"aa", 404)
        self.allow_backup()
        self.call("POST", self.recording, self.parent, b"aa", 403)
        self.call("POST", self.recording, self.toy, b"aa", 415)
        self.call("GET", self.recording, self.toy, status=404)
        self.post_recording(b"aa", 404, self.recording[:-1])
        self.post_recording(b"aa", 404, self.recording.upper())
        self.post_recording(b"", 400)
        self.post_recording(b"123", 400)
        headers = {**self.toy, "Content-Type":"application/octet-stream", "Content-Length":"640002"}
        self.call("POST", self.recording, headers, b"", 413)
        with patch("server.shutil.disk_usage") as usage:
            usage.return_value.free = server.RESERVE
            self.post_recording(b"aa", 507)
        with patch.object(self.app, "paired", side_effect=[True, False]):
            self.post_recording(b"aa", 403)
        while self.app.allow("127.0.0.1", "recording", 30):
            pass
        self.post_recording(b"aa", 429)
        self.assertEqual(self.catalog.manage(), [])

    @patch("server.voice.recognize", return_value="我要听")
    def test_partial_only_recognizes_and_reuses_connection(self, recognize):
        self.http.is_toy = True
        self.app.intent = None
        headers = {**self.toy, "Content-Type":"application/octet-stream", "Connection":"keep-alive"}
        with patch.object(self.app.agent, "turn") as turn, closing(HTTPConnection(*self.addr, timeout=4)) as client:
            for pcm in (b"ab", bytes(160000)):
                client.request("POST", "/partial", pcm, headers)
                response = client.getresponse()
                expected = '{"text":"我要听"}'.encode()
                self.assertEqual(response.status, 200)
                self.assertEqual(response.getheader("Content-Length"), str(len(expected)))
                self.assertEqual(response.read(), expected)
                self.assertIsNotNone(client.sock)
                if len(pcm) == 2:
                    previous = client.sock
                else:
                    self.assertIs(previous, client.sock)
                self.assertEqual(recognize.call_args.args[0], pcm)
            turn.assert_not_called()
        self.assertEqual(self.catalog.manage(), [])
        recognize.return_value = "我"*255 + "𠮷"
        out = self.call("POST", "/partial", headers, b"ab")
        self.assertEqual(json.loads(out)["text"], "我"*255)
        recognize.return_value = ""
        self.assertEqual(self.call("POST", "/partial", headers, b"ab"), b'{"text":""}')
        recognize.side_effect = ValueError("upstream error")
        self.call("POST", "/partial", headers, b"ab", 503)

    def test_final_decoder_never_extends_an_expired_upload(self):
        self.http.is_toy = True
        headers = {**self.toy, "Content-Type":"application/octet-stream", "X-Toy-Final":"1"}
        with patch("server.monotonic", side_effect=[100, 100, 102.5]), \
             patch.object(self.app, "allow", return_value=True), \
             patch.dict("os.environ", BABYBOX_ASR="vosk"), \
             patch.object(self.app.captions, "transcribe", return_value="迟到") as decode:
            self.call("POST", "/partial", headers, b"ab", 408)
            decode.assert_not_called()

    def test_reject_duplicate_final_markers(self):
        self.http.is_toy = True
        with closing(HTTPConnection(*self.addr, timeout=4)) as client:
            client.putrequest("POST", "/partial")
            client.putheader("X-Toy-Key", self.key)
            client.putheader("Content-Type", "application/octet-stream")
            client.putheader("Content-Length", "2")
            client.putheader("X-Toy-Final", "1")
            client.putheader("X-Toy-Final", "1")
            client.endheaders(b"ab")
            self.assertEqual(client.getresponse().status, 400)

    def test_final_upload_extends_on_progress_but_stops_at_absolute_limit(self):
        from email.message import Message
        from unittest.mock import Mock

        for final, arrivals, status in (
            (True, [2, 4, 6], 200),
            (False, [2, 4, 6], 408),
            (True, [2, 4, 6, 8.1], 408),
            (True, [2, 4.5], 408),
        ):
            with self.subTest(final=final, arrivals=arrivals):
                req = Mock()
                req.headers = Message()
                req.headers["Content-Type"] = "application/octet-stream"
                req.headers["X-Toy-Key"] = self.key
                req.size = 2 * len(arrivals)
                req.headers["Content-Length"] = str(req.size)
                if final:
                    req.headers["X-Toy-Final"] = "1"
                now = [0.]
                times = iter(arrivals)

                def chunk(size):
                    now[0] = next(times)
                    return b"ab"

                req.rfile.read1.side_effect = chunk
                req.app.captions.transcribe.return_value = "天空"
                with patch("server.monotonic", side_effect=lambda: now[0]):
                    server.Handler.partial(req)
                self.assertEqual(req.reply.call_args.args[0], status)
                if status == 200:
                    req.app.captions.transcribe.assert_called_once_with(b"ab" * len(arrivals), 8.)
                else:
                    req.app.captions.transcribe.assert_not_called()

    def test_cloud_asr_receives_only_final_audio_unless_explicitly_enabled(self):
        self.http.is_toy = True
        headers = {**self.toy, "Content-Type":"application/octet-stream"}
        with patch.object(self.app.captions, "transcribe", return_value="完成") as decode, \
             patch.dict("os.environ", BABYBOX_ASR="doubao", BABYBOX_CLOUD_PREVIEWS="0") as env:
            result = self.call("POST","/partial",headers,b"ab")
            self.assertEqual(json.loads(result), {"text":""})
            decode.assert_not_called()
            self.call("POST","/partial",{**headers,"X-Toy-Final":"1"},b"abcd")
            self.assertEqual(decode.call_count,1)
            self.assertEqual(decode.call_args.args[0],b"abcd")
            env["BABYBOX_CLOUD_PREVIEWS"] = "1"
            self.call("POST","/partial",headers,b"ab")
            self.assertEqual(decode.call_count,2)

    def test_only_final_speech_can_take_longer_than_a_preview(self):
        self.http.is_toy = True
        headers = {**self.toy, "Content-Type":"application/octet-stream"}
        final = {**headers, "X-Toy-Final":"1"}

        def slow_decoder(pcm, deadline):
            return "天空" if deadline >= 103.36 else None

        with patch("server.monotonic", return_value=100), \
             patch.object(self.app.captions, "transcribe", side_effect=slow_decoder) as decode, \
             patch.dict("os.environ", BABYBOX_ASR="vosk") as env:
            self.call("POST", "/partial", headers, b"ab", 503)
            self.assertEqual(decode.call_args.args[1], 102.4)
            out = self.call("POST", "/partial", final, b"ab")
            self.assertEqual(json.loads(out), {"text":"天空"})
            self.assertEqual(decode.call_args.args[1], 108.)
            self.call("POST", "/partial", {**headers, "X-Toy-Final":"no"}, b"ab", 400)
            env["BABYBOX_ASR"] = "doubao"
            self.call("POST", "/partial", final, b"ab")
            self.assertEqual(decode.call_args.args[1], 108.)

    @patch("server.voice.recognize", return_value="字幕")
    def test_partial_request_boundaries(self, recognize):
        headers = {**self.toy, "Content-Type":"application/octet-stream"}
        self.call("POST", "/partial", self.parent, b"aa", 404)
        self.http.is_toy = True
        self.call("GET", "/partial", headers, status=404)
        self.call("POST", "/partial", self.parent, b"aa", 403)
        self.call("POST", "/partial", self.toy, b"aa", 415)
        self.call("POST", "/partial", headers, b"", 400)
        self.call("POST", "/partial", headers, b"abc", 400)
        self.call("POST", "/partial", {**headers,"Content-Length":"160002"}, b"", 413)
        recognize.assert_not_called()
        with patch.object(self.app,"paired", side_effect=[True,True,False]):
            self.call("POST", "/partial", headers, b"aa", 403)
        owner = hashlib.sha256(bytes.fromhex(self.key)).digest()
        for _ in range(95):
            self.assertTrue(self.app.allow(owner,"partial",96))
        self.call("POST", "/partial", headers, b"aa", 429)
        self.assertEqual(recognize.call_count, 1)

    def test_paired_agent(self):
        from test_agent import BASE, say
        path = "/agent"
        data = json.dumps(BASE).encode()
        headers = {**self.toy, "Content-Type": "application/json"}
        self.call("POST", path, self.parent, data, 404)
        self.http.is_toy = True
        self.call("POST", path, self.parent, data, 403)
        self.call("POST", path, headers, data, 503)  # no configured key
        self.call("GET", path, self.toy, status=404)
        self.call("POST", path, self.toy, data, 415)
        self.call("POST", path, headers, b"x"*4097, 413)
        for bad in (b"{}", b"[]", b"null", b"bad", b'{"text":"a","text":"b"}'):
            self.call("POST", path, headers, bad, 400)
        with patch.object(self.app.agent.model, "respond", return_value=say("雨是小水滴。")):
            result = self.call("POST", path, headers, data)
            self.assertEqual(result, '{"action":0,"clip":0,"answer":"雨是小水滴。"}'.encode())
        def revoke(*args):
            (self.root/"paired").write_text("")
            return say("好")
        with patch.object(self.app.agent.model, "respond", side_effect=revoke):
            self.call("POST", path, headers, data, 403)

    def test_agent_disconnect_before_commit(self):
        from test_agent import BASE, ask, say
        self.http.is_toy = True
        headers = {**self.toy, "Content-Type":"application/json"}
        data = json.dumps(dict(BASE,text="记住我喜欢蓝色")).encode()
        replies = [ask("create_memory",slot="color",value="蓝色"), say("记住了。")]
        with patch("server.connection_alive",side_effect=[True,True,False]), \
                patch.object(self.app.agent.model,"respond",side_effect=replies):
            self.call("POST", "/agent", headers, data, 403)
        with patch.object(self.app.agent.model,"respond",side_effect=[ask("search_memory",slot="all"),say("还不知道")]) as model:
            self.call("POST", "/agent", headers, json.dumps(dict(BASE,text="我喜欢什么")).encode())
            self.assertNotIn("蓝色", str(model.call_args))

    def test_limit(self):
        for _ in range(20):
            self.call('GET','/',status=401)
        self.call('GET','/',self.parent,status=429)

    @patch('server.shutil.disk_usage')
    def test_headroom(self,usage):
        usage.return_value.free = 12 * 1024**3
        self.call('PUT','/api/videos?name=title',self.parent,b'00',507)

    def test_family(self):
        self.call('GET','/',status=401)
        self.call('GET','/',self.toy,status=401)
        self.call('GET','/',dict(self.parent,Host='other'),status=403)
        self.assertIn(b'BabyBox',self.call('GET','/',self.parent))
        self.call('POST','/recognize',self.parent,b'01',404)
        self.call('PUT','/api/videos',{'Authorization':self.parent['Authorization']},b'00',403)
        self.call('PUT','/api/videos?name=test',self.parent,b'bad',400)
        self.assertEqual(json.loads(self.call('GET','/api/videos',self.parent)),[])
        video=Path(__file__).resolve().parents[2]/'tools/library/fixtures/train.mp4'
        entry=json.loads(self.call('PUT','/api/videos?name=train',self.parent,video.read_bytes()))
        self.assertEqual(entry['name'],'train')
        self.assertTrue(self.call('GET','/api/thumb/1',self.parent).startswith(b'\xff\xd8'))
        self.call('PATCH','/api/videos/1',self.parent,b'{}',400)
        self.call('PATCH','/api/videos/2',self.parent,b'{"name":"new"}',404)
        self.call('PATCH','/api/videos/1',self.parent,b'{"name":"new","enabled":false}')
        self.assertFalse(json.loads(self.call('GET','/api/videos',self.parent))[0]['enabled'])
        self.http.is_toy=True
        self.call('GET','/play/1',self.toy,status=404)
        self.http.is_toy=False
        self.call('PATCH','/api/videos/1',self.parent,b'{"name":"new","enabled":true}')
        self.http.is_toy=True
        self.assertGreater(len(self.call('GET','/play/1',self.toy)),300000)

    @patch('server.voice.recognize',return_value='我要听歌')
    def test_toy(self,recognize):
        self.http.is_toy=True
        self.call('GET','/api/videos',self.parent,status=403)
        self.call('GET','/api/videos',self.toy,status=404)
        self.call('GET','/play/25',self.toy,status=404)
        self.call('POST','/recognize',self.toy,b'1',400)
        self.call('POST','/recognize',self.toy,b'1'*160002,413)
        self.assertEqual(self.call('POST','/recognize',self.toy,bytes(32000)),b'2 17')
        self.decision.decide.assert_called_with('我要听歌')
        recognize.side_effect=ValueError()
        self.call('POST','/recognize',self.toy,bytes(32000),503)

    def test_missing_pair_and_speech_quota(self):
        self.http.is_toy=True
        paired=self.root/'paired'
        paired.rename(self.root/'pending')
        self.call('POST','/recognize',self.toy,b'00',403)
        (self.root/'pending').rename(paired)
        for _ in range(15):
            self.assertTrue(self.app.allow('127.0.0.1','speech',15))
        self.call('POST','/recognize',self.toy,b'00',429)
        self.decision.decide.assert_not_called()

    def test_private_host_on_both_ports(self):
        for toy,headers in ((False,self.parent),(True,self.toy)):
            self.http.is_toy=toy
            self.call('GET','/',dict(headers,Host='other.invalid'),status=403)
            with closing(HTTPConnection(*self.addr,timeout=10)) as client:
                client.putrequest('GET','/')
                for name,value in headers.items():
                    client.putheader(name,value)
                client.putheader('Host','other.invalid')
                client.endheaders()
                self.assertEqual(client.getresponse().status,403)

    def test_request_boundaries(self):
        self.call('PUT','/api/videos?name=demo',dict(self.parent,Origin='https://other'),b'00',403)
        self.call('PUT','/api/videos?name=demo',self.parent,b'',413)
        self.call('PUT','/api/videos',self.parent,b'00',400)
        self.call('PATCH','/api/videos/1',self.parent,b' '*8193,413)
        self.call('GET','/',dict(self.parent,**{'Content-Length':'-1'}),status=400)
        self.call('GET','/',dict(self.parent,**{'Transfer-Encoding':'chunked'}),status=400)
        with self.app.convert:
            self.call('PUT','/api/videos?name=demo',self.parent,b'00',409)

    def test_parent_clips_and_ranges(self):
        for script in ('app.js','video-trim.js','styles.css'):
            self.assertGreater(len(self.call('GET','/'+script,self.parent)),100)
        raw=(Path(__file__).resolve().parents[2]/'tools/library/fixtures/train.mp4').read_bytes()
        path='/api/videos?name=demo&tags=video&kind=video&start=0.2&end=1.2'
        entry=json.loads(self.call('PUT',path,self.parent,raw))
        self.assertEqual(entry['seconds'],1)
        self.assertEqual(self.call('GET','/api/source/1',dict(self.parent,Range='bytes=8-27'),status=206),raw[8:28])
        self.assertEqual(self.call('GET','/api/source/1',dict(self.parent,Range='bytes=-20'),status=206),raw[-20:])
        self.call('GET','/api/source/1',dict(self.parent,Range='bytes=40-2'),status=416)
        self.call('GET','/api/source/1',self.toy,status=401)
        self.call('GET','/api/source/123',self.parent,status=404)
        changed=json.loads(self.call('POST','/api/clip/1',self.parent,b'{"name":"new","kind":"video","start":2,"end":3.2}'))
        self.assertEqual(changed['seconds'],1.2)
        self.assertEqual(self.call('GET','/api/source/2',self.parent),raw)
        self.assertEqual(len(list(self.root.glob('*.source'))),1)
        self.call('POST','/api/clip/1',self.parent,b'{"name":"bad","start":2,"end":1}',400)
        self.call('POST','/api/clip/1',self.parent,b'{}',400)
        self.call('PATCH','/api/videos/1',self.parent,b'{"name":"demo","enabled":false}')
        copy=json.loads(self.call('POST','/api/clip/1',self.parent,b'{"name":"hidden","start":0,"end":0.4}'))
        self.assertFalse(copy["enabled"])
        self.call('PUT',path+'&kind=music',self.parent,b'00',400)
        self.http.is_toy=True
        self.call('GET','/api/source/1',self.toy,status=404)

    @patch('server.voice.recognize', return_value='为什么能飘起来')
    def test_spoken_answer(self, recognize):
        from replies import REPLY_MIN, ReplyUnavailable
        replies=Mock()
        replies.fetch.return_value=b'audio'
        self.http.app=server.Application(self.root,self.catalog,self.decision,replies)
        self.decision.decide.return_value=(4,REPLY_MIN)
        url=f'/play/{REPLY_MIN}'
        self.call('GET',url,self.parent,status=404)
        self.http.is_toy=True
        self.call('GET',url,status=403)
        replies.fetch.assert_not_called()
        self.assertEqual(self.call('POST','/recognize',self.toy,bytes(32000)),f'4 {REPLY_MIN}'.encode())
        self.assertEqual(self.call('GET',url,self.toy),b'audio')
        replies.fetch.assert_called_once_with(REPLY_MIN)
        replies.fetch.side_effect=ReplyUnavailable()
        self.call('GET',url,self.toy,status=503)
        replies.fetch.side_effect=KeyError()
        self.call('GET',url,self.toy,status=404)

    def test_lost_pair_during_recognition(self):
        self.http.is_toy=True
        def changed(_):
            (self.root/'paired').write_text('0'*64)
            return "我要留言"
        with patch('server.voice.recognize',side_effect=changed):
            self.call("POST","/recognize",self.toy,bytes(32000),403)
        self.decision.decide.assert_not_called()

    @patch("server.voice.synthesize",return_value=b"\x01\x00"*3200)
    @patch("server.voice.recognize",return_value="月亮为什么会发光")
    def test_assistant_round_trip(self,asr,tts):
        from intent import Intent
        self.http.is_toy=True
        model=Mock()
        model.respond.return_value={"role":"assistant","content":"月亮把太阳的光反射给了我们。"}
        cache=server.ReplyCache()
        bot=server.Assistant(server.DeviceTools(Intent(self.catalog)),model,cache)
        self.addCleanup(bot.reset)
        self.http.app=server.Application(self.root,self.catalog,bot,cache)
        code,clip=map(int,self.call('POST','/recognize',self.toy,bytes(32000)).split())
        self.assertEqual(code,4)
        url=f"/play/{clip}"
        self.assertGreater(len(self.call('GET',url,self.toy)),6400)
        new='04'*32
        (self.root/'paired').write_text(hashlib.sha256(bytes.fromhex(new)).hexdigest())
        replacement={'X-Toy-Key':new}
        self.call('GET',url,replacement,status=404)
        self.call('GET',url,self.toy,status=403)
        asr.return_value="你好"
        self.call('POST','/recognize',replacement,bytes(32000))
        self.assertNotIn("月亮",str(model.respond.call_args))
        self.call('GET',url,replacement,status=404)
        asr.side_effect=ValueError("ASR unavailable")
        self.assertEqual(self.call('POST','/recognize',replacement,bytes(32000)),b"12 0")

    def test_image_upload_policy_and_versioned_thumbnails(self):
        upload = '/api/videos?name=photo&tags=green&kind=image'
        raw = picture()
        with patch("server.IMAGE_LIMIT", 8):
            self.call("PUT",upload,self.parent,raw,413)
        self.call("PUT",upload,self.parent,b"no image",400)
        self.call("PUT",upload+"&end=1",self.parent,raw,400)
        entry = json.loads(self.call("PUT",upload,self.parent,raw))
        self.assertEqual(entry["kind"], "image")
        self.assertEqual(self.call("GET","/api/source/1",self.parent),raw)
        self.call("POST","/api/clip/1",self.parent,b'{"name":"new","kind":"image","start":0,"end":0.1}',400)
        self.http.is_toy = True
        self.assertEqual(self.call("GET","/sync",self.toy),b"[]")
        v2 = {**self.toy,"X-Toy-Media":"mjpeg20","X-Toy-Catalog":"2"}
        item, = json.loads(self.call("GET","/sync",v2))
        self.assertEqual(item["kind"],23)
        suffix = f"/{item['id']}/{item['asset']}"
        url = "/thumb" + suffix
        self.call("GET",url,status=403)
        self.call("GET","/thumb/1/"+'f'*32,v2,status=404)
        packet = self.call("GET",url,v2)
        self.assertEqual(self.call("GET","/sync"+suffix,v2),packet)
        self.assertEqual(len(packet),item["bytes"])
        with closing(self.catalog.connect()) as db:
            self.assertEqual(db.execute("SELECT SUM(plays) FROM videos").fetchone()[0],0)
        with closing(HTTPConnection(*self.addr,timeout=10)) as client:
            client.request("GET","/play/1",headers=v2)
            response = client.getresponse()
            self.assertEqual(response.getheader("X-Toy-Asset"), item["asset"])
            self.assertEqual(response.read(), packet)
        self.catalog.revoke(item["id"])
        for path in (url, "/sync"+suffix, "/play/1"):
            self.call("GET",path,v2,status=404)
        self.assertEqual(self.call("GET","/sync",v2),b"[]")

    def test_frame_rate_negotiation(self):
        demo=Path(__file__).resolve().parents[2]/"tools/library/fixtures/train.mp4"
        item=self.catalog.add(demo,"火车","",start=.4,end=1.4)
        self.http.is_toy=True
        fast=dict(self.toy,**{"X-Toy-Media":"mjpeg20"})
        for headers,fps in ((self.toy,10),(fast,20)):
            entry,=json.loads(self.call("GET","/sync",headers))
            url=f"/sync/{entry['id']}/{entry['asset']}"
            packets=self.call("GET",url,headers)
            self.assertEqual(len(packets),entry["bytes"])
            self.assertEqual(packets,self.call("GET","/play/1",headers))
            for _ in range(fps):
                length=int.from_bytes(packets[:4],"little")
                self.assertEqual(length>>31,fps==20)
                pos=4+32000//fps
                end=pos+(length&0x7fffffff)
                self.assertEqual(packets[pos:pos+2],b"\xff\xd8")
                self.assertEqual(packets[end-2:end],b"\xff\xd9")
                packets=packets[end:]
            self.assertFalse(packets)
        self.catalog.revoke(item["id"])
        self.call("GET",url,fast,status=404)
        self.call("GET","/play/1",fast,status=404)

    def test_paired_sync_snapshot(self):
        demo=Path(__file__).resolve().parents[2]/"tools/library/fixtures/train.mp4"
        item=self.catalog.add(demo,"磁悬浮列车","磁悬浮")
        self.call("GET","/sync",self.parent,status=404)
        self.http.is_toy=True
        self.call("GET","/sync",status=403)
        manifest=json.loads(self.call("GET","/sync",self.toy))
        self.assertEqual(len(manifest),1)
        entry=manifest[0]
        self.assertEqual(set(entry),{"asset","id","name","kind","tags","bytes"})
        self.assertEqual((entry["id"],entry["name"],entry["kind"]),(item["id"],"磁悬浮列车",2))
        url=f"/sync/{entry['id']}/{entry['asset']}"
        self.call("GET",url,status=403)
        self.call("GET","/sync/1/"+'f'*32,self.toy,status=404)
        self.assertEqual(len(self.call("GET",url,self.toy)),entry["bytes"])
        with closing(self.catalog.connect()) as db:
            self.assertEqual(db.execute("SELECT SUM(plays) FROM videos").fetchone()[0],0)
        self.catalog.revoke(item["id"])
        self.call("GET",url,self.toy,status=404)
        self.assertEqual(json.loads(self.call("GET","/sync",self.toy)),[])

    def test_media_only_install_has_no_provider_dependency(self):
        with patch('server.credential',side_effect=AssertionError("cloud disabled")), \
             patch('server.voice.recognize',side_effect=AssertionError("no transcription")):
            self.http.app=server.create_app(self.root,self.catalog)
            self.http.is_toy=True
            self.assertEqual(self.call("GET","/sync",self.toy),b"[]")
            self.call("POST","/recognize",self.toy,b"00",404)
        (self.root/"speech").write_text("fixture")
        (self.root/"ark").write_text("fixture")
        # Media-only containers may mount an existing private volume. Never
        # attempt to initialize the legacy model or read provider credentials.
        with patch.dict('os.environ', {'STUDIO_MEDIA_ONLY':'1'}), \
             patch('server.credential',side_effect=AssertionError("cloud disabled")):
            self.assertIsNone(server.create_app(self.root,self.catalog).intent)
        with patch("server.credential",return_value="fixture"):
            self.assertIsInstance(server.create_app(self.root,self.catalog).intent,server.Assistant)

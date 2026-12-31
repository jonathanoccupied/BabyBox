"""Parent-side voice tests use no household data, physical devices or external services."""
import json
import os
from io import BytesIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch
import wave

from test_agent import ask, say
import tts


class VoiceLabTests(unittest.TestCase):
    def setUp(self):
        self.addCleanup(patch.stopall)
        patch.dict(os.environ, {"PATH": os.environ.get("PATH", "")}, clear=True).start()
        patch("voice.request", side_effect=AssertionError("cloud ASR/TTS")).start()
        patch("requests.Session.post", side_effect=AssertionError("network")).start()
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def lab(self, **env):
        import voice_lab
        from agent import ChatModel
        with patch.dict(os.environ, env):
            return voice_lab.VoiceLab(self.root, self.root, ChatModel(self.root))

    def test_image_build_probes_vosk_on_arm_and_x86(self):
        path = Path(__file__).with_name("Dockerfile")
        offline = path.read_text().split("FROM base AS offline")[1].split("FROM base AS media")[0]
        self.assertIn("libatomic1", offline)
        self.assertIn("import vosk", offline)

    @patch("tts._run", return_value=b"")
    def test_light_voice_receives_mandarin_numbers(self, run):
        tts._espeak("BabyBox 音量３０，135关，0.25米，80%。", tts._PRESETS["gentle"])
        self.assertEqual(run.call_args.args[1].decode(), "贝比盒 音量三十，一百三十五关，零点二五米，百分之八十。")

    def test_nothing_external_and_no_arbitrary_prompts(self):
        lab = self.lab(BABYBOX_AI_PROVIDER="openai", BABYBOX_ASR="doubao", BABYBOX_VOICE="doubao")
        self.assertEqual(lab.settings()["source"], "external")
        for mode in ("voice","asr","ai"):
            self.assertEqual(lab.check(mode)["state"], "skipped")
        with self.assertRaises(ValueError):
            lab.preview("gentle", "ducks")
        self.assertFalse(lab.save("gentle", "bright"))
        self.assertEqual(self.lab().check("asr")["state"], "off")
        self.assertEqual(self.lab().check("ai")["state"], "off")
        with self.assertRaises(ValueError):
            self.lab().preview("gentle", "untrusted")
        with self.assertRaises(ValueError):
            self.lab().preview("unknown", "ducks")
        self.assertEqual(list(self.root.iterdir()), [])

    def test_local_synthesis_is_real_and_presets_are_isolated(self):
        lab = self.lab()
        with patch("tts.synthesize", return_value=b"\x12\x30"*16000) as synth:
            with wave.open(BytesIO(lab.preview("bright","numbers"))) as wav:
                self.assertEqual((wav.getframerate(),wav.getnchannels(),wav.getnframes()),(16000,1,16000))
            self.assertEqual(synth.call_args.kwargs["preset"], "bright")
            self.assertEqual(lab.settings()["preset"], "gentle")
            self.assertEqual(lab.check("voice")["state"], "ok")
            self.assertTrue(lab.save("gentle","bright"))
            self.assertEqual(self.lab().settings()["source"], "saved")
            self.assertEqual(self.lab().settings()["preset"], "bright")
            self.assertFalse(lab.save("gentle","calm"))  # stale tab
            locked = self.lab(BABYBOX_VOICE_PRESET="calm")
            self.assertEqual(locked.settings()["source"], "locked")
            self.assertEqual(locked.settings()["preset"], "calm")
            self.assertFalse(locked.save("calm","bright"))
            self.assertEqual(self.lab(BABYBOX_VOICE="piper").settings()["preset"], "gentle")
            synth.return_value = bytes(32000)
            self.assertEqual(lab.check("voice")["state"], "error")
            with self.assertRaises(ValueError):
                lab.save("bright","other")

    def test_asr_requires_the_right_words_and_a_real_decoding(self):
        lab = self.lab(BABYBOX_ASR="vosk")
        self.assertEqual(lab.check("asr")["state"], "error")
        folder = self.root / "vosk-model" / "am"
        folder.mkdir(parents=True)
        (folder / "final.mdl").write_bytes(b"test")
        with patch("voice_lab.sample",return_value=b"ab"*16000), \
                patch("offline_asr.recognize", return_value="打开相册") as decode:
            self.assertEqual(lab.check("asr")["state"],"ok")
            self.assertEqual(decode.call_args.args[1],folder.parent)
            decode.return_value = "无关"
            self.assertEqual(lab.check("asr")["state"],"error")
            decode.side_effect = OSError("secret path")
            failure = lab.check("asr")
            self.assertEqual(failure["state"], "error")
            self.assertNotIn("secret", json.dumps(failure))

    def test_chat_requires_local_endpoint_and_valid_tool_and_short_reply(self):
        for url in ("https://cloud.example.com/v1", "https://remote.example.com"):
            lab = self.lab(BABYBOX_AI_PROVIDER="ollama", BABYBOX_AI_BASE_URL=url)
            self.assertEqual(lab.check("ai")["state"],"skipped")
            self.assertNotIn(url, json.dumps(lab.settings()))
        lab = self.lab(BABYBOX_AI_PROVIDER="ollama")
        with patch.object(lab.model,"respond") as call:
            call.side_effect = [ask("open_menu",menu="image"),say("两只。")]
            self.assertEqual(lab.check("ai")["state"],"ok")
            self.assertEqual(call.call_count,2)
            for wrong in (say("可以"),ask("open_menu",menu="video"),ask("device_control",operation="record")):
                call.side_effect = [wrong]
                self.assertEqual(lab.check("ai")["state"],"error")
            call.side_effect = [ask("open_menu",menu="image"),say("三只。")]
            self.assertEqual(lab.check("ai")["state"],"error")
        self.assertEqual(list(self.root.iterdir()), [])

    def test_diagnostics_do_not_leak_or_silently_switch(self):
        lab = self.lab(BABYBOX_VOICE="piper")
        with patch("tts.synthesize",side_effect=RuntimeError("private path")) as synth:
            result = lab.check("voice")
            self.assertEqual(result["state"],"error")
            self.assertNotIn("private path",json.dumps(result))
            synth.assert_called_once()
            self.assertFalse(list(self.root.iterdir()))

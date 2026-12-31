"""Vosk tests run without model downloads or network access."""
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from time import monotonic
import unittest
from unittest.mock import Mock, patch

import voice
import offline_asr


class RecognitionTests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.private = Path(folder.name)
        self.model = self.private/"vosk-model"
        self.model.mkdir()
        self.vosk = Mock()
        self.recognizer = self.vosk.KaldiRecognizer.return_value
        self.recognizer.FinalResult.return_value = '{"text":"打开 音乐"}'
        self.addCleanup(patch.stopall)
        patch.dict("sys.modules",vosk=self.vosk).start()
        patch.object(voice,"PRIVATE",self.private).start()
        patch.dict(os.environ,BABYBOX_ASR="vosk").start()
        self.network = patch.object(voice,"request",side_effect=AssertionError("no remote voice")).start()

    def test_one_model_fresh_recognizers_and_no_cloud(self):
        self.assertEqual(voice.recognize(bytes(3200)),"打开音乐")
        self.assertEqual(voice.PartialASR().transcribe(bytes(3200),monotonic()+2),"打开音乐")
        self.vosk.Model.assert_called_once_with(str(self.model))
        self.assertEqual(self.vosk.KaldiRecognizer.call_count,2)
        self.recognizer.AcceptWaveform.assert_called_with(bytes(3200))
        self.network.assert_not_called()

    def test_separate_model_mount(self):
        with patch.dict(os.environ,BABYBOX_VOSK_MODEL=str(self.private)):
            self.assertEqual(voice.recognize(bytes(3200)),"打开音乐")
            self.vosk.Model.assert_called_once_with(str(self.private))
            self.network.assert_not_called()

    def test_disabled_does_not_send_even_with_existing_key(self):
        (self.private/"speech").write_text("fixture")
        os.environ["BABYBOX_ASR"]="off"
        with self.assertRaises(ValueError):
            voice.recognize(bytes(3200))
        self.assertIsNone(voice.PartialASR().transcribe(bytes(3200),monotonic()+1))
        self.network.assert_not_called()
        self.vosk.Model.assert_not_called()

    def test_missing_model_runtime_and_invalid_input_do_not_download(self):
        for samples in (b"",b"0",bytes(160002)):
            with self.assertRaises(ValueError):
                voice.recognize(samples)
        with self.assertRaises(TimeoutError):
            voice.recognize(b"aa",deadline=monotonic()-1)
        self.model.rmdir()
        with self.assertRaises(ValueError):
            voice.recognize(b"aa")
        self.vosk.Model.assert_not_called()
        self.model.mkdir()
        with patch.dict("sys.modules",vosk=None), self.assertRaises(ValueError):
            voice.recognize(b"aa")
        self.vosk.Model.side_effect = Exception("native backend unavailable")
        with self.assertRaises(ValueError):
            voice.recognize(b"aa")
        self.network.assert_not_called()

    def test_invalid_and_empty_results(self):
        for data in ("","{}","[]",'{"text":4}','{"text":"a\\u0000b"}'):
            self.recognizer.FinalResult.return_value=data
            with self.assertRaises(ValueError):
                voice.recognize(b"aa")
        self.recognizer.FinalResult.return_value='{"text":""}'
        self.assertEqual(voice.recognize(b"aa"),"")
        self.recognizer.FinalResult.return_value='{"text":"hello world"}'
        self.assertEqual(voice.recognize(b"aa"),"hello world")

    def test_no_embedded_personal_speaker(self):
        self.assertEqual(voice.speaker(self.private),"")
        with patch.object(voice, "SPEAKER",""), self.assertRaises(ValueError):
            voice.synthesize("你好")
        (self.private/"speaker").write_text("fixture_0123\n")
        self.assertEqual(voice.speaker(self.private),"fixture_0123")
        (self.private/"speaker").write_text("invalid speaker")
        with self.assertRaises(ValueError):
            voice.speaker(self.private)

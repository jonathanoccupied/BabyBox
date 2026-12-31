"""Local TTS contract, privacy and provider selection."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest
from unittest.mock import patch
from io import BytesIO
import wave

import tts

_TEST_MODEL = os.getenv('BABYBOX_TEST_PIPER_MODEL')


def tone():
    buf = BytesIO()
    with wave.open(buf, 'wb') as fh:
        fh.setparams((1, 2, 22050, 0, 'NONE', 'NONE'))
        fh.writeframes(b'\x20\x01' * 22050)
    return buf.getvalue()


class SpeechTests(unittest.TestCase):
    def setUp(self):
        env = patch.dict(os.environ, {'PATH': os.environ.get('PATH', '')}, clear=True)
        env.start()
        self.addCleanup(env.stop)

    def test_default_is_offline_and_presets_are_distinct(self):
        self.assertEqual(tts.provider(), 'espeak')
        voices = set()
        with patch('tts._run', side_effect=[tone(), b'ab'] * 3) as run:
            for preset in ('gentle', 'bright', 'calm'):
                os.environ['BABYBOX_VOICE_PRESET'] = preset
                self.assertEqual(tts.synthesize('你好'), b'ab')
                args = run.call_args_list[-2].args
                self.assertEqual(args[0][0], 'espeak-ng')
                self.assertNotIn('你好', str(args[0]))
                self.assertEqual(args[1], '你好'.encode())
                voices.add(tuple(args[0]))
        self.assertEqual(len(voices), 3)

    def test_16khz_mono_output(self):
        with patch('tts._espeak', return_value=tone()):
            result = tts.synthesize('你好')
            self.assertEqual(len(result), 32000)
            self.assertTrue(any(result))

    def test_provider_is_opt_in(self):
        with patch('voice.synthesize', return_value=b'ok') as cloud:
            os.environ['BABYBOX_VOICE'] = 'doubao'
            self.assertEqual(tts.synthesize('听一听'), b'ok')
            cloud.assert_called_once_with('听一听')
            os.environ['BABYBOX_VOICE'] = 'typo'
            with self.assertRaises(ValueError):
                tts.synthesize('你好')
            cloud.assert_called_once()

    def test_fail_closed_when_piper_missing(self):
        os.environ.update(BABYBOX_VOICE='piper', BABYBOX_PIPER_MODEL='/nonexistent/voice.onnx')
        with patch('voice.synthesize') as cloud:
            with self.assertRaises(RuntimeError):
                tts.synthesize('再来一次')
            cloud.assert_not_called()

    def test_no_paid_fallback_or_tool_injection(self):
        for value in ('', ' ', None, 3, 'a'*121, 'a\x00', '[[abc]]', '换\n行', '\u0001'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                tts.synthesize(value)
        os.environ['BABYBOX_VOICE_PRESET'] = '--help'
        with self.assertRaises(ValueError):
            tts.synthesize('小熊')

    def test_missing_command_and_timeout(self):
        for err in (FileNotFoundError(), subprocess.TimeoutExpired('test', 1),
                    subprocess.CalledProcessError(1, 'test')):
            with self.subTest(err=err), patch('subprocess.run', side_effect=err):
                with self.assertRaises(RuntimeError):
                    tts.synthesize('保密的内容')

    def test_audio_limits(self):
        for bad in (b'', b'a', bytes(640002), None):
            with self.subTest(size=len(bad) if bad is not None else None):
                with patch('tts._run', side_effect=[tone(), bad]), self.assertRaises(ValueError):
                    tts.synthesize('嗯')
        with patch('tts._espeak', return_value=b'broken'):
            with self.assertRaises(ValueError):
                tts.synthesize('哦')

    def test_queue_rejects_burst(self):
        with tts._SLOTS, tts._SLOTS, self.assertRaises(RuntimeError):
            tts.synthesize('你好')

    def test_volume_and_stage_numbers_are_natural_mandarin(self):
        self.assertEqual(tts._spoken('BabyBox 音量80，共135关。'), '贝比盒 音量八十，共一百三十五关。')
        self.assertEqual(tts._spoken('2026年，10、11、103、120、1010、05'), '二零二六年，十、十一、一百零三、一百二十、一零一零、零五')

    def test_pinyin_tokens_mandarin_only(self):
        keys = ['^', '$', 'n', 'i', '2', '_', 'h', 'ao', '3', '！']
        ids = {name: [idx] for idx, name in enumerate(keys)}
        self.assertEqual(tts._tokens(['ni2', 'hao3', '！'], ids), [0, 2, 3, 4, 5, 6, 7, 8, 5, 9, 5, 1])
        for words in (['！'], ['qv3'], ['a', 'b', 'x']):
            with self.subTest(words=words), self.assertRaises(ValueError):
                tts._tokens(words, ids)

    @unittest.skipUnless(os.getenv('BABYBOX_TEST_PIPER_MODEL'), 'Optional local ONNX model')
    def test_piper_runtime(self):
        from hashlib import sha256
        with patch.dict(os.environ, BABYBOX_PIPER_MODEL=_TEST_MODEL, BABYBOX_VOICE='piper'):
            audio = []
            for preset in ('gentle', 'bright', 'calm'):
                os.environ['BABYBOX_VOICE_PRESET'] = preset
                output = tts.synthesize('欢迎来到小特实验室。这里有135关游戏！')
                self.assertGreater(len(output), 32000)
                self.assertLessEqual(len(output), 640000)
                audio.append(sha256(output).hexdigest())
            self.assertEqual(len(set(audio)), 3)

    def test_only_verified_local_piper_model(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'voice.onnx'
            path.write_bytes(b'bad model')
            Path(str(path)+'.json').write_text('{}')
            os.environ.update(BABYBOX_VOICE='piper', BABYBOX_PIPER_MODEL=str(path))
            with self.assertRaises(RuntimeError):
                tts.synthesize('你好')


if __name__ == '__main__':
    unittest.main()

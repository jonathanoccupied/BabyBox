"""Private prompts must never generate bills or replace public files by default."""
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase
from unittest.mock import patch

import prompts


class PromptTest(TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        for key, val in {'PROJECT': self.root, 'SPEAKER': 'test'}.items():
            item = patch.object(prompts, key, val)
            item.start()
            self.addCleanup(item.stop)
        item = patch.object(prompts, 'synthesize', return_value=b'\x03\x01'*8000)
        self.speech = item.start()
        self.addCleanup(item.stop)

    def test_start_announces_xiaote_without_repeating_the_wake_phrase(self):
        self.assertEqual(prompts.LINES["start"], "你好呀，我是小特。叫叫我，或者点点小熊吧。")

    def test_default_plan_is_offline_and_read_only(self):
        with redirect_stdout(StringIO()) as out:
            prompts.main([])
        self.assertIn('13', out.getvalue())
        self.speech.assert_not_called()
        self.assertEqual(list(self.root.iterdir()), [])

    def test_no_cloud_call_without_budget_and_speaker(self):
        for args in (['--synthesize'], ['--synthesize', '--max-new', '12'], ['--max-new', '13']):
            with self.assertRaises(SystemExit), redirect_stderr(StringIO()):
                prompts.main(args)
        with self.assertRaises(SystemExit), redirect_stderr(StringIO()), patch.object(prompts, 'SPEAKER', ''):
            prompts.main(['--synthesize', '--max-new', '13'])
        self.speech.assert_not_called()

    def test_private_stage_preserves_public_assets_and_reuses_cache(self):
        with redirect_stdout(StringIO()), patch.object(prompts, 'LINES', {'star': '晚安。', 'record': '说吧。'}):
            prompts.main(['--synthesize', '--max-new', '2'])
            self.assertEqual(self.speech.call_count, 2)
            prompts.main(['--synthesize', '--max-new', '0'])
            self.assertEqual(self.speech.call_count, 2)
        dest = self.root/'build-local/doubao-prompts/media'
        self.assertTrue((dest/'voices/star.mp3').is_file())
        self.assertTrue((dest/'prompts/record.mp3').is_file())
        self.assertFalse((self.root/'media').exists())

    def test_invalid_pcm_is_not_cached(self):
        self.speech.return_value = bytes(3201)
        with self.assertRaises(ValueError), redirect_stdout(StringIO()):
            prompts.main(['--synthesize', '--max-new', '13'])
        self.assertEqual(list(self.root.rglob('*.pcm')), [])

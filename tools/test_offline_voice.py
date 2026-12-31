"""Offline asset checks. No provider credentials or network requests."""
from contextlib import redirect_stdout
from io import StringIO
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

import offline_voice as offline


class AssetTests(unittest.TestCase):
    def test_source_lists(self):
        self.assertEqual(len(offline.PROMPTS), 13)
        self.assertEqual(len(offline.LAB), 13)
        self.assertEqual(len(offline.LESSON), 13)
        self.assertEqual(len(offline.reading.groups()), 1685)
        self.assertIn('cang2', offline.reading.groups())

    def test_recipes_and_sources_match(self):
        with patch.object(offline.reading.voice, 'synthesize', side_effect=AssertionError):
            offline.verify(offline.ROOT)

    def test_refuse_mixed_audio_or_changes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = root/'media/reading.bin'
            data.parent.mkdir()
            data.write_bytes(b'not a lesson')
            with self.assertRaises((ValueError, OSError)):
                offline.verify(root)

    def test_wa2_uses_complete_vowel_instead_of_unreliable_carrier_cut(self):
        with patch.object(offline.piper, 'pronounce', return_value=b'other') as normal, \
                patch.object(offline.piper, 'prompt', return_value=b'isolated') as isolated:
            self.assertEqual(offline.pronounce('wa2', None), b'isolated')
            isolated.assert_called_once_with('wa2 。', None, 1.49)
            self.assertEqual(offline.pronounce('cang2', None), b'other')
            normal.assert_called_once_with('cang2', None)

    def test_existing_installer_paths_are_recognized_and_verified(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'voice.onnx').write_bytes(b'test')
            (root/'voice.onnx.json').write_text('{}')
            with self.assertRaisesRegex(ValueError, r'voice\.onnx'):
                offline.piper.load_model(root)

    def test_wrong_model_does_not_change_staged_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'chaowen.onnx').write_bytes(b'test')
            dest = root/'out'
            with self.assertRaises(ValueError):
                offline.build(root, dest)
            self.assertFalse(dest.exists())

    def test_no_personalized_voices_or_unmatched_keys(self):
        self.assertEqual((offline.ROOT/'media/lab.bin').read_bytes()[:4], b'LA01')
        with ZipFile(offline.ROOT/offline.BANK) as voices:
            self.assertEqual(set(voices.namelist()), set(offline.reading.groups()))
            self.assertIsNone(voices.testzip())

    @unittest.skipUnless(os.getenv('BABYBOX_TEST_PIPER_DIR'), 'Optional local Mandarin model')
    def test_stage_compatible_packs_without_cloud(self):
        folder = Path(os.environ['BABYBOX_TEST_PIPER_DIR'])
        seed = os.environ.get('BABYBOX_TEST_PIPER_SEED')
        with tempfile.TemporaryDirectory() as tmp, patch.object(
                offline.reading.voice, 'synthesize', side_effect=AssertionError):
            dest = Path(tmp)/'stage'
            offline.build(folder, dest, Path(seed) if seed else None)
            offline.verify(dest)
            self.assertTrue((dest/'media/prompts/start.mp3').is_file())

    def test_piper_voices_require_complete_input(self):
        with self.assertRaises(ValueError):
            offline.render(None, 'empty')

    def test_cli_offline_validation(self):
        with redirect_stdout(StringIO()) as captured:
            offline.main(['--verify'])
        self.assertIn('Verified', captured.getvalue())


if __name__ == '__main__':
    unittest.main()

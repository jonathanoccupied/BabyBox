"""Offline tests for the BabyBox speaker and the device's LA01 cue order."""
import tempfile
from pathlib import Path
from struct import unpack_from
import unittest
from unittest.mock import patch

import numpy as np
import make_audio as lab


class TestLabVoice(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.cache = Path(temp.name) / 'audio'
        self.out = Path(temp.name) / 'media/lab.bin'
        self.out.parent.mkdir()
        self.out.write_bytes(b'original')
        self.raw = (10000*np.sin(np.arange(16000)*.12)).astype('<i2').tobytes()

    def test_offline_by_default(self):
        with patch.object(lab.voice, 'synthesize') as synth:
            with self.assertRaises(FileNotFoundError):
                lab.build(self.cache, self.out)
            synth.assert_not_called()
        self.assertEqual(self.out.read_bytes(), b'original')

    def test_one_second_at_correct_rate_and_cached_replay(self):
        with patch.object(lab.voice, 'synthesize', return_value=self.raw) as synth:
            lab.build(self.cache, self.out, generate=True)
            self.assertEqual([c.args[0] for c in synth.call_args_list], list(lab.CUES))
            first = self.out.read_bytes()
            lab.build(self.cache, self.out)
            self.assertEqual(synth.call_count, 13)
        self.assertEqual(first, self.out.read_bytes())
        self.assertEqual(first[:4], b'LA01')
        cursor = 4
        for i in range(13):
            length, = unpack_from('<H', first, cursor)
            self.assertEqual(length, 5760 if i == 6 else 4000)
            cursor += length + 2
        self.assertEqual(cursor, len(first))

    def test_private_copy_is_separate_bounded_and_offline_by_default(self):
        root = self.cache.parent
        copy = root / "lab-lines.txt"
        out = root / "lab-extra.bin"
        with patch.object(lab.voice, 'synthesize', return_value=self.raw) as synth:
            for invalid in ["", "A", "A\nB\n", "A\nB\nC\nD", "A"*25+"\nB\nC"]:
                copy.write_text(invalid)
                with self.assertRaises(ValueError):
                    lab.personal(root, generate=True)
            copy.write_text("A\nB\nC")
            with self.assertRaises(FileNotFoundError):
                lab.personal(root)
            synth.assert_not_called()
            lab.personal(root, generate=True)
            self.assertEqual([c.args for c in synth.call_args_list], [("A",), ("B",), ("C",)])
            lab.personal(root)
            self.assertEqual(len(out.read_bytes()),13206)
            self.assertEqual(self.out.read_bytes(), b'original')

    def test_invalid_or_oversized_speech_preserves_existing_pack(self):
        for raw in [b'', b'odd', bytes(32000), self.raw[:2000], self.raw*5, self.raw*2]:
            with self.subTest(size=len(raw)), tempfile.TemporaryDirectory() as folder:
                with patch.object(lab.voice, 'synthesize', return_value=raw):
                    with self.assertRaises(ValueError):
                        lab.build(Path(folder), self.out, generate=True)
                self.assertEqual(self.out.read_bytes(), b'original')

    def test_service_failure_can_resume(self):
        with patch.object(lab.voice, 'synthesize', side_effect=[self.raw, TimeoutError()]):
            with self.assertRaises(TimeoutError):
                lab.build(self.cache, self.out, generate=True)
        self.assertEqual(self.out.read_bytes(), b'original')
        with patch.object(lab.voice, 'synthesize', return_value=self.raw) as synth:
            lab.build(self.cache, self.out, generate=True)
            self.assertEqual(synth.call_count, 12)


if __name__ == '__main__':
    unittest.main()

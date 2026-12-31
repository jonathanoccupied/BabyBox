"""Verify the full public hint bank and its correspondence with the native guide."""
from pathlib import Path
import re
import unittest
import zlib
from library import pack

ROOT = Path(__file__).resolve().parents[1]


class Hints(unittest.TestCase):
    def test_hints_cover_each_variant_group_in_display_order(self):
        from lab.hints import HINTS
        guide = (ROOT / "components/app_hello/lab/guide.h").read_text()
        titles = re.findall(r'\{"([^"]+)","[^"]+","[^"]+"\}', guide)
        wanted = [t for i, t in enumerate(titles) if i not in (0, 10, 20, 30)]
        self.assertEqual([t for t, _, _ in HINTS], wanted)
        self.assertEqual(len(wanted), 41)
        for _, text, words in HINTS:
            self.assertEqual(len(text), len(words.split()))

    def test_validation(self):
        bank = (ROOT / 'media/hints.bin').read_bytes()
        self.assertLessEqual(len(bank), 410000)
        self.assertEqual(pack.check_hints(bank), bank)
        damaged = bytearray(bank)
        damaged[11] ^= 1
        for blob in [b'', bank[:7], bank[:-1], bank+b'\0', damaged, b'LH02'+bank[4:]]:
            with self.assertRaises(ValueError):
                pack.check_hints(blob)

    def test_bad_size_with_correct_checksum(self):
        for size in (399,16001):
            block = size.to_bytes(2,'little') + bytes(size)
            data = b'LH01' + (block + zlib.crc32(block).to_bytes(4,'little')) * 41
            with self.assertRaises(ValueError):
                pack.check_hints(data)


if __name__ == '__main__':
    unittest.main()

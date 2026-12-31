import struct
from pathlib import Path
import tempfile
import unittest

import pack
import train


class AnimationTest(unittest.TestCase):
    def test_roll_and_parallax(self):
        start, later = train.scene(0.0), train.scene(1.2)
        self.assertNotEqual(start, later)
        self.assertIn("<svg", start)
        self.assertIn("rotate(", later)

    def test_sound(self):
        self.assertEqual(len(train.effects()), train.RATE * train.SECONDS * 2)
        self.assertGreater(max(x[0] for x in struct.iter_unpack("<h", train.effects())), 200)

    def test_import_sample(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            src = root / "videos/train.mp4"
            train.render(src)
            stream = pack.video(src, 15, 10, 1258291)
            cursor, frames, nonzero = 0, 0, False
            while cursor < len(stream):
                length, = struct.unpack_from("<I", stream, cursor)
                cursor += 4
                nonzero |= any(stream[cursor:cursor + 3200])
                cursor += 3200 + length
                frames += 1
            self.assertTrue(nonzero)
            self.assertEqual(frames, train.SECONDS * 10)
            self.assertEqual(cursor, len(stream))
            self.assertLessEqual(cursor, 1258291)

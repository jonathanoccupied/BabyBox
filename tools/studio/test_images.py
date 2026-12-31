"""Device image format, cover art and immutable family originals."""
from contextlib import closing
from io import BytesIO
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import wave

from PIL import Image
from catalog import Catalog
from encoding import JPEG_LIMIT, PCM_BYTES
from images import preview, still
from test_catalog import short_video


def picture(fmt="PNG", size=(700, 360), color=(12, 204, 40), **kwargs):
    buffer = BytesIO()
    Image.new("RGB", size, color).save(buffer, fmt, **kwargs)
    return buffer.getvalue()


class ImageLibrary(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.lib = Catalog(Path(temp.name) / "db")
        self.input = Path(temp.name) / "upload"

    def unpack(self, packet):
        size, = struct.unpack_from("<I", packet)
        self.assertLessEqual(size, JPEG_LIMIT)
        self.assertEqual(packet[4:4 + PCM_BYTES], bytes(PCM_BYTES))
        jpeg = packet[4 + PCM_BYTES:]
        self.assertEqual(len(jpeg), size)
        self.assertIn(b"\xff\xc0", jpeg)
        with Image.open(BytesIO(jpeg)) as image:
            self.assertEqual(image.size, (480, 480))
            self.assertFalse(image.info.get("progressive"))
            self.assertFalse(image.getexif())
            return image.copy()

    def test_image_runtime_without_pillow(self):
        self.input.write_bytes(picture())
        script = """
import sys
from pathlib import Path
sys.modules["PIL"] = None
from images import audio_cover, preview, still
frame, mime = still(Path(sys.argv[1]))
assert mime == "image/png"
for jpeg in (frame, audio_cover("music", "a123b4567890"), audio_cover("voice", "a123b4567890")):
    assert preview(jpeg).startswith(b"\\xff\\xd8")
"""
        subprocess.run([sys.executable, "-B", "-c", script, str(self.input)],
                       cwd=Path(__file__).parent, check=True, timeout=20)

    def test_formats_source_and_crop(self):
        for fmt in ("JPEG", "PNG", "WEBP"):
            uploaded = picture(fmt)
            self.input.write_bytes(uploaded)
            ident = self.lib.add(self.input, "小星星", "绿色", kind="image")["id"]
            source, mime = self.lib.source(ident)
            self.assertEqual(source.read_bytes(), uploaded)
            self.assertEqual(mime, "image/" + fmt.lower())
            frame = self.unpack(self.lib.stream(ident, fast=True).read_bytes())
            self.assertGreater(frame.getpixel((0, 0))[1], 175)
            with Image.open(self.lib.thumb(ident)) as thumb:
                self.assertEqual(thumb.size, (480, 480))
            self.assertEqual(self.lib.search("绿色", kind="image")[0]["id"], ident)
        self.assertEqual(self.lib.sync_snapshot(), [])
        self.assertEqual(len(self.lib.sync_snapshot(images=True)), 3)

    def test_orientation_and_transparency(self):
        image = Image.new("RGBA", (800, 400))
        image.paste("red", (0, 0, 400, 400))
        image.paste("black", (650, 0, 800, 400))
        exif = Image.Exif()
        exif[274] = 6
        image.save(self.input, "PNG", exif=exif)
        ident = self.lib.add(self.input, "双拼", "", kind="image")["id"]
        frame = self.unpack(self.lib.stream(ident).read_bytes())
        self.assertLess(frame.getpixel((240, 48))[1], 20)
        self.assertGreater(min(frame.getpixel((240, 478))), 230)

    def test_noisy_large_frame_bounded(self):
        image = Image.frombytes("RGB", (480, 480), random.Random(7).randbytes(480 * 480 * 3))
        image.save(self.input, "PNG")
        ident = self.lib.add(self.input, "彩色点", "", kind="image")["id"]
        full = self.lib.stream(ident).read_bytes()
        self.unpack(full)
        row, = self.lib.sync_snapshot(images=True)
        small = self.lib.preview_packet(ident, row["asset"])
        self.assertLess(len(small), 32 * 1024)
        self.assertLess(len(small), len(full))
        self.unpack(small)

    def test_preview_requires_expected_jpeg_and_converts_progressive(self):
        for data in (picture("PNG", size=(480, 480)), picture("JPEG", size=(240, 240))):
            with self.assertRaises(ValueError):
                preview(data)
        tile = preview(picture("JPEG", size=(480, 480), progressive=True))
        self.assertLessEqual(len(tile), 28 * 1024)
        with Image.open(BytesIO(tile)) as image:
            self.assertEqual(image.size, (480, 480))
            self.assertFalse(image.info.get("progressive"))

    def test_source_pixel_limit_applies_before_resize(self):
        self.input.write_bytes(picture(size=(800, 400)))
        with patch("images.PIXEL_LIMIT", 800 * 400 - 1):
            with self.assertRaises(ValueError):
                still(self.input)

    def test_reject_invalid_image_animated_or_time_range(self):
        animated = [picture(fmt, save_all=True, append_images=[Image.new("RGB", (700, 360))])
                    for fmt in ("PNG", "WEBP")]
        for data in (b"<svg/>", b"bad", picture()[:60], *animated, picture("GIF"), picture("TIFF")):
            self.input.write_bytes(data)
            with self.assertRaises(ValueError):
                self.lib.add(self.input, "不可用", "", kind="image")
        self.input.write_bytes(picture())
        with self.assertRaises(ValueError):
            self.lib.add(self.input, "无选区", "", kind="image", end=.1)
        self.assertEqual(self.lib.manage(), [])
        self.assertFalse(list(self.lib.root.glob("*.source")))

    def test_existing_audio_and_new_offline_covers(self):
        with wave.open(str(self.input), "wb") as f:
            f.setparams((1, 2, 16000, 0, "NONE", "NONE"))
            f.writeframes(bytes(6400))
        covers = set()
        for kind in ("music", "voice", "voice"):
            ident = self.lib.add(self.input, "滴答", "", kind=kind)["id"]
            row = self.lib.sync_snapshot()[0]
            cover = self.lib.preview_packet(ident, row["asset"])
            self.assertLess(len(cover), 32768)
            self.assertGreater(max(self.unpack(cover).getpixel((10, 10))), 120)
            self.assertTrue(self.lib.sync_asset(ident, row["asset"]).read_bytes().startswith(cover))
            self.lib.thumb(ident).unlink()
            self.assertEqual(self.lib.preview_packet(ident, row["asset"]), cover)
            covers.add(cover)
        self.assertEqual(len(covers), 3)
        self.assertEqual(len(list(self.lib.root.glob("*.source"))), 1)

    def test_legacy_video_and_symlink_guard(self):
        short_video(self.input)
        ident = self.lib.add(self.input, "视频", "")["id"]
        row, = self.lib.sync_snapshot()
        self.unpack(self.lib.preview_packet(ident, row["asset"]))
        path = self.lib.thumb(ident)
        path.write_bytes(picture('JPEG', size=(320, 240)))
        self.unpack(self.lib.preview_packet(ident, row["asset"]))
        path.unlink()
        self.unpack(self.lib.preview_packet(ident, row["asset"]))
        path.symlink_to(self.input)
        with self.assertRaises(KeyError):
            self.lib.preview_packet(ident, row["asset"])

    def test_legacy_catalog_ignores_images_before_limit(self):
        short_video(self.input)
        ident = self.lib.add(self.input, "视频", "")["id"]
        with closing(self.lib.connect()) as db, db:
            for i in range(256):
                row = db.execute("INSERT INTO videos(name,tags,seconds,asset) VALUES ('p','',0,?)",
                                 (f"{i:032x}",))
                db.execute("INSERT INTO details VALUES (?,'image','','',0,0,0,NULL,'')", (row.lastrowid,))
        self.assertEqual([x["id"] for x in self.lib.sync_snapshot()], [ident])

"""Exercise real FFmpeg conversion, lookup, persistence and concurrent use."""
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

import catalog


def short_video(path, audio=True):
    cmd = ["ffmpeg", "-v", "error", "-nostdin", "-f", "lavfi", "-i",
           "color=c=yellow:s=64x100:r=20:d=0.4"]
    if audio:
        cmd.extend(["-f", "lavfi", "-i", "anoisesrc=d=0.1:color=pink", "-c:a", "aac"])
    subprocess.run([*cmd, "-f", "mp4", "-c:v", "mpeg4", str(path)], check=True)


def grayscale(jpeg):
    return subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-f", "mjpeg", "-i", "pipe:0",
                           "-pix_fmt", "gray", "-f", "rawvideo", "pipe:1"],
                          input=jpeg, capture_output=True, check=True).stdout


class CatalogTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.folder = self.root / "catalog"
        self.clip = self.root / "upload.tmp"
        short_video(self.clip)
        self.library = catalog.Catalog(self.folder)

    def add(self, name="山间的小动物", tags="小狗，大象"):
        return self.library.add(self.clip, name, tags)

    def test_wifi_sidecar_preserves_original_and_timebase(self):
        ident=self.add()['id']
        before=self.library.stream(ident,fast=True)
        data=before.read_bytes()
        self.assertTrue(self.library.prepare_wifi(ident))
        self.assertFalse(self.library.prepare_wifi(ident))
        self.assertEqual(before.read_bytes(),data)
        updated=self.library.stream(ident,fast=True)
        self.assertEqual(updated.suffix,'.wifi')
        self.assertEqual(self.library.stream(ident).suffix,'.bin')
        snap,=self.library.sync_snapshot(fast=True)
        self.assertEqual(snap['bytes'], updated.stat().st_size)
        self.assertEqual(updated,self.library.sync_asset(ident,snap['asset'],fast=True))
        def samples(path):
            with path.open('rb') as f:
                while header:=f.read(4):
                    n=struct.unpack('<I',header)[0]
                    self.assertTrue(n>>31)
                    yield f.read(1600)
                    f.seek(n&0x7fffffff,1)
        self.assertEqual(list(samples(before)),list(samples(updated)))
        self.library.revoke(ident)
        self.assertFalse(self.library.prepare_wifi(ident))
        with self.assertRaises(KeyError):
            self.library.sync_asset(ident,snap['asset'],fast=True)

    def test_parent_controls(self):
        ident=self.add()['id']
        self.library.update(ident,"小狗","汪汪",False)
        self.assertEqual(self.library.list(),[])
        self.assertEqual(self.library.search("小狗"),[])
        self.assertEqual(self.library.search(""),[])
        self.assertFalse(self.library.manage()[0]["enabled"])
        self.assertTrue(self.library.thumb(ident).is_file())
        with self.assertRaises(KeyError):
            self.library.stream(ident)
        with self.assertRaises(ValueError):
            self.library.update(ident,"小狗","汪汪","false")
        self.library.update(ident,"小狗","汪汪",True)
        self.assertEqual(self.library.search("汪汪")[0]["id"],ident)
        self.assertTrue(self.library.stream(ident).is_file())

    def test_refresh_variants_keeps_original_and_skips_revoked(self):
        ident=self.add()["id"]
        item,=self.library.sync_snapshot()
        original=self.library.root/(item["asset"]+".bin")
        older=original.read_bytes()
        for path in self.library.root.glob("*.fast"):
            path.unlink()
        self.assertTrue(self.library.prepare_video(ident))
        self.assertFalse(self.library.prepare_video(ident))
        self.assertEqual(original.read_bytes(),older)
        self.assertEqual(self.library.stream(ident).suffix,".lite")
        self.assertEqual(self.library.stream(ident,fast=True).suffix,".fast")
        self.library.revoke(ident)
        self.assertFalse(self.library.prepare_video(ident))

    def test_stream_and_thumb(self):
        no_audio = self.root / "no-audio.mp4"
        short_video(no_audio, audio=False)
        for src in [self.clip, no_audio]:
            entry = self.library.add(src, "火车", "小熊开火车")
            self.assertTrue(entry["source"] and entry["kind"]=="video")
            self.assertEqual(entry["seconds"], 0.4)
            with self.library.stream(entry["id"]).open("rb") as stream:
                frames = []
                for i in range(4):
                    size, = struct.unpack("<I", stream.read(4))
                    self.assertLessEqual(size, 196608)
                    pcm = stream.read(3200)
                    if i == 0:
                        self.assertEqual(any(pcm), src == self.clip)
                    if i == 3:
                        self.assertFalse(any(pcm))
                    jpeg = stream.read(size)
                    self.assertTrue(jpeg.startswith(b"\xff\xd8") and jpeg.endswith(b"\xff\xd9"))
                    sof = jpeg.index(b"\xff\xc0")
                    self.assertEqual(struct.unpack_from(">HH", jpeg, sof + 5), (480, 480))
                    frames.append(jpeg)
                self.assertFalse(stream.read())
            self.assertIn(self.library.thumb(entry["id"]).read_bytes(), frames)

    def test_device_crop_fills_square_without_stretching(self):
        # The device displays the encoded 480 x 480 picture without upscaling.
        for width, height, sar in [(160, 90, 1), (90, 160, 1), (90, 90, 1), (160, 180, 2)]:
            with self.subTest(width=width, height=height, sar=sar):
                source = self.root / f"{width}x{height}-{sar}.mp4"
                subprocess.run([
                    "ffmpeg", "-v", "error", "-nostdin", "-f", "lavfi", "-i",
                    f"color=white:s={width}x{height}:r=20:d=0.4,"
                    f"drawbox=x=(iw-30)/2:y=(ih-{30*sar})/2:w=30:h={30*sar}:c=gray:t=fill,"
                    f"setsar={sar}",
                    "-c:v", "mpeg4", str(source)], check=True)
                entry = self.library.add(source, "测试", "")
                self.assertEqual(entry["seconds"], 0.4)
                pixels = grayscale(self.library.thumb(entry["id"]).read_bytes())
                self.assertEqual(len(pixels), 480 * 480)
                rows = [pixels[i:i+480] for i in range(0, len(pixels), 480)]
                self.assertGreater(min(min(row) for row in rows), 75)
                self.assertGreater(rows[240][0],200)
                # A marker one third of the square crop must become 160 x 160 even with SAR 2.
                for line in [rows[240], pixels[240::480]]:
                    marker = [i for i, pixel in enumerate(line) if pixel < 190]
                    self.assertAlmostEqual(len(marker), 160, delta=5)
                    self.assertAlmostEqual((marker[0] + marker[-1]) / 2, 239.5, delta=5)

    def test_bookworm_filter_compatibility(self):
        # Debian bookworm's FFmpeg 5.1 scale filter lacks this option.
        self.assertNotIn("reset_sar", catalog.FILTER)

    def test_one_frame_clip_survives_10fps_conversion(self):
        source = self.root / "flash.mp4"
        subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-f", "lavfi", "-i",
                        "color=white:s=160x90:r=25:d=0.04", "-c:v", "mpeg4", str(source)], check=True)
        entry = self.library.add(source, "一闪", "")
        self.assertEqual(entry["seconds"], 0.1)

    def test_delayed_audio_starts_with_bright_frame(self):
        source = self.root / "sync.mov"
        subprocess.run([
            "ffmpeg", "-v", "error", "-nostdin", "-f", "lavfi", "-i",
            "color=black:s=160x90:r=20:d=0.4,drawbox=c=white:t=fill:enable='gte(t,0.2)'",
            "-itsoffset", "0.2", "-f", "lavfi", "-i", "anoisesrc=r=16000:d=0.2",
            "-c:a", "pcm_s16le", "-c:v", "mpeg4", str(source)], check=True)
        entry = self.library.add(source, "音画", "")
        self.assertEqual(entry["seconds"], 0.4)
        with self.library.stream(entry["id"]).open("rb") as stream:
            for expected in [False, False, True, True]:
                size, = struct.unpack("<I", stream.read(4))
                self.assertEqual(any(stream.read(3200)), expected)
                self.assertEqual(grayscale(stream.read(size))[240*480+240] > 180, expected)
            self.assertFalse(stream.read())

    def test_bear_in_title_is_not_an_address(self):
        bear = self.add("小熊", "动物")
        self.add("大象", "动物")
        for phrase in ("小熊", "我想看小熊", "小特小特，我想看小熊", "你好，小特，播放小熊的视频"):
            with self.subTest(phrase=phrase):
                self.assertEqual(self.library.search(phrase)[0]["id"], bear["id"])

    def test_save_edit_reopen_and_ranking(self):
        first = self.add("A", "小火车，铁轨，树")
        second = self.add("小火车出发啦", "清晨")
        third = self.add()
        self.clip.unlink()
        db = catalog.Catalog(self.folder)
        self.assertEqual(len(db.list()), 3)
        self.assertEqual(db.search("小特，小特，我想看小火车呀！")[0]["id"], second["id"])
        self.assertEqual(db.search("我要看汪汪")[0]["id"], third["id"])
        self.assertEqual(db.search("我想看呜呜车")[0]["id"], second["id"])
        self.assertEqual(len(db.search("火车", 1)), 1)
        self.assertEqual(db.search("海底的鲨鱼"), [])
        db.stream(first["id"])
        self.assertEqual(db.search("")[0]["id"], first["id"])
        self.assertEqual(db.search("我想看视频")[0]["id"], first["id"])
        changed = db.update(first["id"], "  大挖掘机  ", "黄色卡车")
        self.assertEqual(changed["name"], "大挖掘机")
        self.assertEqual(db.search("挖挖机")[0]["id"], first["id"])
        self.assertTrue(0 < db.search("挖土机")[0]["score"] <= 1)
        self.assertEqual(db.search("铁轨"), [])
        self.assertEqual(len(db.search("火车")), 1)
        self.assertEqual(db.search("小火车出发拉")[0]["id"], second["id"])

    def test_concurrent_add_search_and_edit(self):
        names = ["小熊", "大象", "小狗", "宝宝", "小猫"]
        with ThreadPoolExecutor(max_workers=3) as executor:
            entries = list(executor.map(lambda n: self.add(n, "动物"), names))
            self.assertEqual(len(set(e["id"] for e in entries)), len(names))
            list(executor.map(lambda e: self.library.update(e["id"], e["name"], "动物宝宝"), entries))
            matches = list(executor.map(lambda _: self.library.search("动物宝宝"), names))
        self.assertTrue(all(len(m) == len(names) for m in matches))

    def test_rejected_items_and_no_partial_files(self):
        self.clip.write_bytes(b"broken")
        with self.assertRaises(ValueError):
            self.add()
        self.assertFalse(self.library.list())
        self.assertFalse(list(self.folder.rglob("*.jpg")))
        for bad in ("", "  ", "x" * 101, None, "\x00"):
            with self.assertRaises(ValueError):
                self.add(bad)
        with self.assertRaises(ValueError):
            self.add(tags="a" * 501)
        for bad in (0, 31, True, "2"):
            with self.assertRaises(ValueError):
                self.library.search("熊", bad)
        with self.assertRaises(ValueError):
            self.library.search("车" * 257)
        for operation in (self.library.stream, self.library.thumb):
            with self.assertRaises(KeyError):
                operation(1000000)
        with self.assertRaises(KeyError):
            self.library.update(1234, "不存在", "")

    def test_no_markup_or_unsafe_names_in_paths(self):
        title = "' OR 1=1;--/../../<script>alert(1)</script>"
        entry = self.add(title, "幼儿园")
        self.assertEqual(self.library.list()[0]["name"], title)
        self.assertTrue(self.library.stream(entry["id"]).resolve().is_relative_to(self.folder.resolve()))
        self.assertEqual(self.library.search("' OR 1=1;--")[0]["id"], entry["id"])

    def test_mjpeg_limits(self):
        for invalid in (b"bad", b"\xff\xd8" + b"a" * 65536, b"\xff\xd8\xff\xd9"):
            with self.assertRaises(ValueError):
                list(catalog.jpeg_frames(BytesIO(invalid)))


if __name__ == "__main__":
    unittest.main()

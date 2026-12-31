"""Run from the app directory with python3 -m unittest discover -s tools/library."""
import io
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
import zlib
from contextlib import redirect_stderr, redirect_stdout

import pack


def write_audio(path, samples=1857):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, 16000, 0, "NONE", "NONE"))
        output.writeframes(struct.pack("<h", 321) * samples)


def make_video(path, sound):
    path.parent.mkdir(parents=True, exist_ok=True)
    args = ["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "color=c=red:s=120x200:r=20:d=0.3"]
    if sound:
        args += ["-f", "lavfi", "-i", "anoisesrc=d=0.15:color=pink", "-c:a", "aac"]
    subprocess.run([*args, "-c:v", "mpeg4", str(path)], check=True)


def entries(blob):
    magic, total = struct.unpack_from("<II", blob)
    assert magic == 0x31424444
    position = 8 + 32 * total
    for index in range(total):
        kind, offset, size, zero, name = struct.unpack_from("<IIII16s", blob, 8 + 32 * index)
        assert name[-1] == 0 and zero == 0 and size > 0
        assert offset == (position + 3) & ~3 and not any(blob[position:offset])
        position = offset + size
        yield kind, name.rstrip(b"\0").decode("utf8"), blob[offset:position]
    assert position == len(blob)


class PackTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.media = self.root / "media"
        self.out = self.root / "build" / "library.bin"
        self.args = ["--media", str(self.media), "--output", str(self.out)]

    def run_pack(self, *args):
        with redirect_stdout(io.StringIO()):
            self.assertEqual(pack.main([*self.args, *args]), 0)
        return list(entries(self.out.read_bytes()))

    def invalid(self, *args):
        with redirect_stderr(io.StringIO()), redirect_stdout(io.StringIO()):
            self.assertNotEqual(pack.main([*self.args, *args]), 0)

    def test_reading_is_lossless(self):
        self.media.mkdir()
        path = self.media/'reading.bin'
        data = b'RE01' + struct.pack('<I', 30) + b'HZ01' + b'word'*60000
        path.write_bytes(data)
        (kind, name, packed), = self.run_pack()
        self.assertEqual((kind, name), (6, 'reading'))
        self.assertEqual(packed[:4], b'REZ1')
        self.assertEqual(struct.unpack_from('<I', packed, 4)[0], len(data))
        self.assertEqual(zlib.decompress(packed[8:]), data)
        path.write_bytes(data*3)
        self.invalid()
        path.write_bytes(b'not a course')
        self.invalid()

    def test_course_extension_and_lossless_atlas(self):
        self.media.mkdir()
        atlas = self.root / 'pictures.bin'
        pixels = bytes(range(256)) * 80
        atlas.write_bytes(pixels)
        deck = self.media / 'explore.bin'
        extra = b'HZ01' + struct.pack('<I',12) + bytes(48)
        deck.write_bytes(extra)
        entries = self.run_pack('--atlas', str(atlas))
        self.assertEqual(entries[0], (10, 'explore', extra))
        self.assertEqual(entries[1][:2], (9, 'pictures'))
        self.assertEqual(zlib.decompress(entries[1][2]), pixels)
        for invalid in (b'no', b'HZ01' + bytes(7), b'HZ01' + bytes(512 * 1024)):
            deck.write_bytes(invalid)
            self.invalid()

    def test_offline_narrator_is_independent_and_checked(self):
        self.media.mkdir()
        path = self.media/'story.bin'
        clip = struct.pack("<H", 500)+bytes(500)
        frame = clip+struct.pack("<I", zlib.crc32(clip))
        story = b"ST01"+frame*13
        path.write_bytes(story)
        self.assertEqual(self.run_pack(), [(11, "story", story)])
        for invalid in [b'LH01'+story[4:],story[0:11]+b'X'+story[12:],story[:-1],
                        story+b'0',b'ST01'+frame*12,story+bytes(196000)]:
            path.write_bytes(invalid)
            self.invalid()

    def test_lab_audio(self):
        self.media.mkdir()
        data=b"LA01"+(struct.pack("<H",401)+bytes(401))*13
        lab=self.media/"lab.bin"
        lab.write_bytes(data)
        self.assertEqual(self.run_pack(),[(7,"lab",data)])
        extra=self.root/"local.bin"
        extension=(struct.pack("<H",400)+bytes(400))*3
        extra.write_bytes(extension)
        self.assertEqual(self.run_pack("--lab-extra",str(extra)),
                         [(7,"lab",b"LA02"+data[4:]+extension)])
        self.assertEqual(lab.read_bytes(),data)
        for bad in (extension[:-1],extension+b"x",bytes(8)):
            extra.write_bytes(bad)
            self.invalid("--lab-extra",str(extra))
        write_audio(self.media/"voices"/"hi.wav")
        lab.write_bytes(b"bad")
        self.invalid()
        for invalid in (data[:-1], data+b"x", b"LA01"+bytes(40)):
            lab.write_bytes(invalid)
            self.invalid()
        lab.unlink()
        other=self.root/"external"
        other.write_bytes(data)
        lab.symlink_to(other)
        self.invalid()

    def test_caption_font(self):
        font=pack.PROJECT / "components/app_hello/captions/zh24.bin"
        write_audio(self.media/"prompts"/"bear.wav")
        self.assertEqual(self.run_pack("--font",str(font))[-1], (5,"zh24",font.read_bytes()))

    def test_pack_layout_sort_rounding_stereo_resampling(self):
        write_audio(self.media / "voices/长长长长长长.wav")
        write_audio(self.media / "music/b.WAV")
        write_audio(self.media / "music/a.wav")
        write_audio(self.media / "prompts/play.wav")
        (self.media / "music/.hidden.wav").write_bytes(b"bad")
        (self.media / "music/ok.txt").write_text("ignore")
        subprocess.run(["ffmpeg", "-v", "error", "-i", str(self.media / "music/b.WAV"),
                        "-ar", "44100", "-ac", "2", str(self.media / "music/c.mp3")], check=True)
        found = self.run_pack()
        self.assertEqual([(k, n) for k, n, _ in found],
                         [(2, "a"), (2, "b"), (2, "c"), (3, "长长长长长"), (4, "play")])
        self.assertEqual(found[0][2], struct.pack("<h", 321) * 1857)
        self.assertLessEqual(abs(len(found[2][2]) - 3714), 4)

    def test_video_and_e2e_cli(self):
        make_video(self.media / "videos/a.mp4", True)
        make_video(self.media / "videos/b.mp4", False)
        subprocess.run([sys.executable, str(Path(pack.__file__)), *self.args], check=True,
                       stdout=subprocess.PIPE)
        items = list(entries(self.out.read_bytes()))
        self.assertEqual(len(items), 2)
        for kind, name, data in items:
            self.assertEqual(kind, 1)
            for frame in range(3):
                size, = struct.unpack_from("<I", data)
                pcm, jpeg = data[4:3204], data[3204:3204 + size]
                self.assertEqual(len(pcm), 3200)
                self.assertEqual(any(pcm), name == "a" and frame != 2)
                self.assertTrue(jpeg.startswith(b"\xff\xd8") and jpeg.endswith(b"\xff\xd9"))
                sof = jpeg.index(b"\xff\xc0")
                self.assertEqual(struct.unpack_from(">HH", jpeg, sof + 5), (240, 320))
                data = data[3204 + size:]
            self.assertFalse(data)

    def test_overflow_no_output_damage_and_clip(self):
        write_audio(self.media / "music/b.wav", samples=32000)
        self.out.parent.mkdir()
        self.out.write_bytes(b"old")
        self.invalid("--max-bytes", "8192")
        self.assertEqual(self.out.read_bytes(), b"old")
        result = self.run_pack("--max-bytes", "8192", "--clip-seconds", "0.2")
        self.assertEqual(len(result[0][2]), 6400)

    def test_invalid_names_and_media(self):
        self.invalid()
        write_audio(self.media / "prompts/1234567890abcdef.wav")
        self.invalid()
        self.assertFalse(self.out.exists())

    def test_bad_video_and_audio(self):
        path = self.media / "videos/cracked.mp4"
        path.parent.mkdir(parents=True)
        path.write_bytes(b"broken")
        self.invalid()
        path.unlink()
        bad = self.media / "music/broken.wav"
        bad.parent.mkdir()
        bad.write_bytes(b"not a wave file")
        self.invalid()

    def test_duplicate_prompt(self):
        write_audio(self.media / "prompts/start.wav")
        write_audio(self.media / "prompts/start.mp3")
        self.invalid()

    def test_too_many_files(self):
        for i in range(65):
            write_audio(self.media / f"voices/{i}.wav", 1)
        self.invalid()

    def test_reject_unsupported_limits(self):
        for args in (["--max-bytes", "3670017"], ["--quality", "99"], ["--clip-seconds", "nan"]):
            with self.assertRaises(SystemExit), redirect_stderr(io.StringIO()):
                pack.main([*self.args, *args])


if __name__ == "__main__":
    unittest.main()

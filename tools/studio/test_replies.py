"""In-memory reply tests. No provider credentials or network requests."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import redirect_stderr, redirect_stdout
from io import BytesIO, StringIO
import shutil
import struct
from threading import Event
import time
import unittest
from unittest.mock import patch

import replies
from encoding import PCM_BYTES, jpeg_frames


class ReplyTests(unittest.TestCase):
    def setUp(self):
        self.cache = replies.ReplyCache()
        synth = patch.object(replies.voice, "synthesize", return_value=b"\x02\x05")
        self.synth = synth.start()
        self.addCleanup(synth.stop)
        black = patch.object(replies, "_black_frame", return_value=b"\xff\xd8\xff\xc0\xff\xd9")
        self.black = black.start()
        self.addCleanup(black.stop)

    def test_packets_replay_and_ids(self):
        self.synth.return_value = b"\x01\x02" * (PCM_BYTES // 2 + 1)
        with patch.object(replies.secrets, "randbelow", side_effect=[0, 0, 0x1ffffffe]):
            self.assertEqual(self.cache.prepare("  你好  "), (4, 0x60000000))
            data = self.cache.fetch(0x60000000)
            self.assertIs(data, self.cache.fetch(0x60000000))
            self.synth.assert_called_once_with("你好")
            self.assertEqual(self.cache.prepare("你好"), (4, 0x7ffffffe))
            self.assertEqual(data, self.cache.fetch(0x7ffffffe))
        jpeg = self.black.return_value
        header = struct.pack("<I", len(jpeg))
        first, last = self.synth.return_value[:PCM_BYTES], self.synth.return_value[PCM_BYTES:]
        expected = header + first + jpeg + header + last.ljust(PCM_BYTES, b"\0") + jpeg
        self.assertIsInstance(data, bytes)
        self.assertEqual(data, expected)

    def test_reject_invalid_input(self):
        for text in [None, 123, b"a", "", " \n", "a\0b", "好" * 121]:
            with self.assertRaises(ValueError):
                self.cache.prepare(text)
        self.synth.assert_not_called()
        for identifier in [None, [], True, "123", 123, 0x60000000, 0x7fffffff]:
            with self.assertRaises(KeyError):
                self.cache.fetch(identifier)

    def test_synthesis_errors_hidden(self):
        output = StringIO()
        self.synth.side_effect = [ValueError("private"), TimeoutError("private"), b"",
                                  b"0", None, bytes(30 * 32000 + 2)]
        with redirect_stdout(output), redirect_stderr(output):
            for _ in range(6):
                _, key = self.cache.prepare("private")
                with self.assertRaises(replies.ReplyUnavailable) as caught:
                    self.cache.fetch(key)
                self.assertNotIn("private", str(caught.exception))
                self.assertIsNone(caught.exception.__context__)
        self.assertEqual(output.getvalue(), "")
        self.black.assert_not_called()

    def test_eviction_and_idle_expiry(self):
        keys = []
        for _ in range(7):
            _, key = self.cache.prepare("好")
            self.cache.fetch(key)
            keys.append(key)
        with self.assertRaises(KeyError):
            self.cache.fetch(keys[0])
        for key in keys[1:]:
            self.assertTrue(self.cache.fetch(key))
        short = replies.ReplyCache()
        with patch.object(replies, "TTL", .05):
            _, key = short.prepare("好")
            self.assertTrue(short.fetch(key))
        time.sleep(.1)
        self.assertFalse(short._entries)
        with self.assertRaises(KeyError):
            short.fetch(key)

    def test_deadline_enforced_even_if_timer_is_delayed(self):
        _, key = self.cache.prepare("好")
        self.assertTrue(self.cache.fetch(key))
        with patch.object(replies, "monotonic", return_value=time.monotonic() + 61):
            with self.assertRaises(KeyError):
                self.cache.fetch(key)
        self.assertFalse(self.cache._entries)

    def test_concurrent_replay_single_call(self):
        started, release = Event(), Event()

        def synth(_):
            started.set()
            release.wait(2)
            return b"\x02\x03"

        self.synth.side_effect = synth
        _, key = self.cache.prepare("好")
        self.assertTrue(started.wait(1))
        with ThreadPoolExecutor(6) as pool:
            readers = [pool.submit(self.cache.fetch, key) for _ in range(6)]
            release.set()
            self.assertTrue(all(item.result(1) is readers[0].result() for item in readers))
        self.synth.assert_called_once()

    def test_async_timeout_and_bounded_jobs(self):
        release = Event()
        self.synth.side_effect = lambda _: (release.wait(2), b"\x03\x04")[1]
        try:
            _, key1 = self.cache.prepare("好")
            _, key2 = self.cache.prepare("好")
            with self.assertRaises(replies.ReplyUnavailable):
                self.cache.prepare("好")
            self.assertLessEqual(replies.FETCH_WAIT, 2.6)
            with patch.object(replies, "FETCH_WAIT", .025):
                start = time.monotonic()
                with self.assertRaises(replies.ReplyUnavailable):
                    self.cache.fetch(key1)
                self.assertLess(time.monotonic() - start, .5)
        finally:
            release.set()
        self.assertEqual(self.cache.fetch(key1), self.cache.fetch(key2))
        self.assertEqual(self.synth.call_count, 2)
        self.assertTrue(self.cache.fetch(self.cache.prepare("好")[1]))

    def test_late_or_expired_result_does_not_reappear(self):
        with patch.object(replies, "SYNTHESIS_LIMIT", 0):
            _, key = self.cache.prepare("好")
            with self.assertRaises(replies.ReplyUnavailable):
                self.cache.fetch(key)
        release = Event()
        self.synth.side_effect = lambda _: (release.wait(1), b"\x02\x03")[1]
        try:
            with patch.object(replies, "TTL", .02):
                _, key = self.cache.prepare("好")
                with self.assertRaises(KeyError):
                    self.cache.fetch(key)
        finally:
            release.set()
        with self.assertRaises(KeyError):
            self.cache.fetch(key)

    def test_no_unbounded_random_retry(self):
        with patch.object(replies.secrets, "randbelow", return_value=1):
            _, key = self.cache.prepare("好")
            self.cache.fetch(key)
            with self.assertRaises(replies.ReplyUnavailable):
                self.cache.prepare("好")

    def test_failed_dispatch_rolls_back(self):
        for cls in ("Timer", "Thread"):
            with patch.object(replies, cls) as worker:
                worker.return_value.start.side_effect = RuntimeError
                for _ in range(3):
                    with self.assertRaises(replies.ReplyUnavailable):
                        self.cache.prepare("好")
            self.assertFalse(self.cache._entries)
        self.assertTrue(self.cache.fetch(self.cache.prepare("好")[1]))


class LocalFrameTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("ffmpeg"), "Needs local ffmpeg")
    def test_black_jpeg(self):
        image = replies._black_frame()
        self.assertIs(image, replies._black_frame())
        self.assertEqual(list(jpeg_frames(BytesIO(image))), [image])
        start = image.index(b"\xff\xc0") + 5
        self.assertEqual(struct.unpack(">HH", image[start:start + 4]), (240, 320))


if __name__ == "__main__":
    unittest.main()

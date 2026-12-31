"""Short, replayable spoken responses for the paired toy. No files or text logs."""
from dataclasses import dataclass, field
from functools import lru_cache
from io import BytesIO
import secrets
import struct
from threading import BoundedSemaphore, Event, Lock, Thread, Timer
from time import monotonic

from encoding import PCM_BYTES, RATE, audio_packets, jpeg_frames
import voice

REPLY_MIN = 0x60000000
REPLY_MAX = 0x7FFFFFFE
TTL = 60.0
FETCH_WAIT = 2.6
SYNTHESIS_LIMIT = 12.0
MAX_ENTRIES = 6
MAX_JOBS = 2
MAX_TEXT = 120
MAX_PCM = 30 * RATE * 2


class ReplyUnavailable(RuntimeError):
    """A busy, failed or late reply. Safe to map to HTTP 503."""


@lru_cache(maxsize=1)
def _black_frame():
    # Reuse the studio's native audio-only format and cache its one static JPEG.
    packet = BytesIO()
    audio_packets(BytesIO(b"\0\0"), packet)
    packet.seek(4 + PCM_BYTES)
    image, = jpeg_frames(packet)
    return image


def _pack(pcm):
    if not isinstance(pcm, bytes) or not 0 < len(pcm) <= MAX_PCM or len(pcm) % 2:
        raise ValueError("Invalid reply audio")
    image = _black_frame()
    header = struct.pack("<I", len(image))
    return b"".join(
        header + pcm[i:i + PCM_BYTES].ljust(PCM_BYTES, b"\0") + image
        for i in range(0, len(pcm), PCM_BYTES)
    )


@dataclass
class _Reply:
    expires: float
    deadline: float
    ready: Event = field(default_factory=Event)
    audio: bytes | None = None
    timer: Timer | None = None


class ReplyCache:
    """One cache per server. Reserve REPLY_MIN through REPLY_MAX for /play requests."""

    def __init__(self):
        self._lock = Lock()
        self._entries = {}
        self._slots = BoundedSemaphore(MAX_JOBS)

    def _remove(self, key):
        entry = self._entries.pop(key)
        if entry.timer:
            entry.timer.cancel()
            entry.timer = None
        entry.audio = None
        entry.ready.set()

    def _expire(self, key, entry):
        with self._lock:
            if self._entries.get(key) is entry:
                self._remove(key)

    def _prune(self):
        now = monotonic()
        for key, entry in list(self._entries.items()):
            if entry.expires <= now:
                self._remove(key)

    def _identifier(self):
        for _ in range(8):
            key = REPLY_MIN + secrets.randbelow(REPLY_MAX - REPLY_MIN + 1)
            if key not in self._entries:
                return key
        raise ReplyUnavailable("No reply ID available")

    def _produce(self, key, entry, text):
        audio = None
        try:
            pcm = voice.synthesize(text)
            if monotonic() < entry.deadline:
                audio = _pack(pcm)
        except Exception:
            # Never retain the provider exception or its traceback and request text.
            audio = None
        finally:
            with self._lock:
                if self._entries.get(key) is entry and monotonic() < entry.deadline:
                    entry.audio = audio
                self._slots.release()
                entry.ready.set()

    def prepare(self, text: str) -> tuple[int, int]:
        """Return the device's listen command immediately. No waiting queue."""
        if not isinstance(text, str) or len(text) > MAX_TEXT:
            raise ValueError("Invalid reply text")
        text = text.strip()
        if not text or not text.isprintable():
            raise ValueError("Invalid reply text")
        with self._lock:
            self._prune()
            key = self._identifier()
            if not self._slots.acquire(blocking=False):
                raise ReplyUnavailable("Reply service busy")
            try:
                now = monotonic()
                entry = _Reply(now + TTL, now + SYNTHESIS_LIMIT)
                self._entries[key] = entry
                entry.timer = Timer(TTL, self._expire, args=(key, entry))
                entry.timer.daemon = True
                entry.timer.start()
                Thread(target=self._produce, args=(key, entry, text), daemon=True).start()
            except Exception:
                if key in self._entries:
                    self._remove(key)
                self._slots.release()
                raise ReplyUnavailable("Reply service unavailable") from None
            if len(self._entries) > MAX_ENTRIES:
                # At most MAX_JOBS entries can be pending, including this one.
                oldest = next(k for k, v in self._entries.items() if v.ready.is_set())
                self._remove(oldest)
            return 4, key

    def fetch(self, identifier: int) -> bytes:
        """Return wire bytes, KeyError for a missing ID or ReplyUnavailable on failure."""
        if type(identifier) is not int or not REPLY_MIN <= identifier <= REPLY_MAX:
            raise KeyError(identifier)
        with self._lock:
            self._prune()
            entry = self._entries[identifier]
        # Multiple GETs wait independently. Never hold the cache lock while waiting.
        entry.ready.wait(max(0., min(FETCH_WAIT, entry.deadline - monotonic())))
        with self._lock:
            self._prune()
            if self._entries.get(identifier) is not entry:
                raise KeyError(identifier)
            if entry.audio is None:
                raise ReplyUnavailable("Reply not ready")
            return entry.audio

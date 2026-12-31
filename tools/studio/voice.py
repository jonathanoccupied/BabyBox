"""BabyBox speech recognition with explicit local and optional Doubao backends."""
import base64
from concurrent.futures import ThreadPoolExecutor
from threading import BoundedSemaphore, local
from time import monotonic
from urllib3.util import Timeout
from io import BytesIO
import json
import os
import re
from pathlib import Path
import uuid
import wave
import requests

if __package__:
    from . import offline_asr
    from .providers import asr_provider
else:
    import offline_asr
    from providers import asr_provider

BASE = "https://openspeech.bytedance.com/api/v3/"
PROJECT = Path(__file__).resolve().parents[2]
PRIVATE = Path("/run/xiaote")


def speaker(private):
    source = private / "speaker"
    if source.is_file():
        with source.open(encoding="ascii") as file:
            value = file.read(130).rstrip("\r\n")
            if file.read(1):
                raise ValueError("Invalid Doubao speaker")
    else:
        value = os.environ.get("BABYBOX_DOUBAO_SPEAKER", "")
    if value and not re.fullmatch(r"[a-zA-Z0-9_.-]{1,128}", value):
        raise ValueError("Invalid Doubao speaker")
    return value


SPEAKER = "" if "BABYBOX_LOCAL_DIR" in os.environ else speaker(PRIVATE)


def credential():
    key = os.environ.get("DOUBAO_SPEECH_KEY")
    secret = PRIVATE / "speech"
    if secret.is_file():
        key = secret.read_text().strip()
    if not key or not key.isascii() or not key.isprintable() or " " in key:
        raise ValueError("Invalid or missing DOUBAO_SPEECH_KEY")
    return key


def request(path, resource, payload, *, session=None, deadline=None, **headers):
    fields = {"X-Api-Key": credential(), "X-Api-Resource-Id": resource,
              "X-Api-Request-Id":str(uuid.uuid4()), **headers}
    if session is not None:
        remaining = deadline - monotonic()
        if remaining <= 0:
            raise TimeoutError
        return session.post(BASE+path, json=payload, headers=fields, allow_redirects=False,
                            stream=True, timeout=Timeout(total=remaining, connect=min(1.2,remaining)))
    res = requests.post(BASE+path, json=payload, headers=fields, allow_redirects=False,
                        timeout=(2,15 if path.startswith("tts") else 4))
    if res.status_code != 200:
        raise ValueError(f"Doubao {resource} HTTP {res.status_code} "
                         f"status {res.headers.get('X-Api-Status-Code','-')}")
    return res


def decode_stream(lines):
    pcm = bytearray()
    for line in lines:
        if not line.strip():
            continue
        obj = json.loads(line)
        code = obj.get("code")
        if code == 20000000 and pcm and not len(pcm)%2:
            return bytes(pcm)
        if code != 0:
            raise ValueError(f"Doubao TTS code {code}")
        pcm.extend(base64.b64decode(obj.get("data") or "", validate=True))
    raise ValueError("Incomplete Doubao audio stream")


def synthesize(text):
    if not SPEAKER:
        raise ValueError("Set a Doubao speaker before requesting custom speech")
    params = {"text":text, "speaker":SPEAKER, "model":"seed-tts-2.0-standard",
              "audio_params":{"format":"pcm", "sample_rate":16000,"speech_rate":-5}}
    res = request("tts/unidirectional", "seed-icl-2.0", {"req_params":params})
    return decode_stream(res.iter_lines())


def recognize(samples, *, session=None, deadline=None):
    if not 0 < len(samples) <= 160000 or len(samples)%2:
        raise ValueError("Expected up to 5 seconds of 16 kHz mono audio")
    backend = asr_provider(PRIVATE)
    if backend == "off":
        raise ValueError("Speech recognition disabled")
    if backend == "vosk":
        model = Path(os.environ.get("BABYBOX_VOSK_MODEL", PRIVATE / "vosk-model"))
        return offline_asr.recognize(samples, model, deadline)
    file = BytesIO()
    with wave.open(file, "wb") as wav:
        wav.setparams((1,2,16000,0,"NONE","NONE"))
        wav.writeframes(samples)
    audio = base64.b64encode(file.getvalue()).decode()
    body = {"user":{"uid":"babybox"},"audio":{"data":audio},
            "request":{"model_name":"bigmodel","enable_itn":True}}
    res = request("auc/bigmodel/recognize/flash","volc.bigasr.auc_turbo",body,
                  session=session, deadline=deadline, **{"X-Api-Sequence":"-1"})
    if session is not None:
        try:
            status = res.headers.get("X-Api-Status-Code")
            if res.status_code != 200 or status not in ("20000000","20000003"):
                raise ValueError("ASR unavailable")
            if status == "20000003":
                return ""
            data = bytearray()
            for chunk in res.iter_content(4096):
                if monotonic() >= deadline or len(data) + len(chunk) > 32768:
                    raise ValueError("Invalid ASR response")
                data.extend(chunk)
            result = json.loads(data)["result"]
            if result == {}:
                return ""
            text = result["text"]
            if not isinstance(text,str):
                raise ValueError("Invalid ASR text")
            return text[:256]
        finally:
            res.close()
    status = res.headers.get("X-Api-Status-Code")
    if status != "20000000":
        raise ValueError(f"Doubao ASR status {status}")
    return res.json()["result"]["text"][:256]

PARTIAL_SECONDS = 2.4
LOCAL_FINAL_SECONDS = 5.5


class PartialASR:
    """Bound simultaneous ASR calls and never queue obsolete microphone snapshots."""

    def __init__(self):
        self.workers = ThreadPoolExecutor(max_workers=4, thread_name_prefix="caption")
        self.slots = BoundedSemaphore(4)
        self.local = local()

    def _transcribe(self, samples, deadline):
        try:
            if monotonic() >= deadline:
                return None
            if not hasattr(self.local, "session"):
                self.local.session = requests.Session()
                self.local.session.trust_env = False
            return recognize(samples, session=self.local.session, deadline=deadline)
        finally:
            self.slots.release()

    def transcribe(self, samples, deadline):
        """An empty string confirms silence. None means recognition failed."""
        if monotonic() >= deadline or not self.slots.acquire(False):
            return None
        # The outer deadline also bounds DNS and trickling HTTP responses.
        # No future, PCM, or transcript is retained on the application object.
        try:
            future = self.workers.submit(self._transcribe, samples, deadline)
        except RuntimeError:
            self.slots.release()
            return None
        try:
            text = future.result(timeout=max(0, deadline-monotonic()))
            if not isinstance(text, str) or monotonic() >= deadline:
                return None
            return text.encode("utf-8")[:768].decode("utf-8", "ignore")
        except (OSError, ValueError, LookupError, TypeError, RecursionError, requests.RequestException):
            return None

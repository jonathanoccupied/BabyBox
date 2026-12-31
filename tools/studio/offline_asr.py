"""Local speech recognition for bounded 16 kHz mono signed PCM turns."""
from functools import lru_cache
import json
import re
from threading import Lock
from time import monotonic
import unicodedata

MODEL_LOCK = Lock()


@lru_cache(maxsize=1)
def _load(directory):
    import vosk

    if not directory.is_dir():
        raise ValueError("Missing local Vosk model")
    vosk.SetLogLevel(-1)
    # Explicit filesystem path only. Language and model-name lookup may download data.
    return vosk.Model(str(directory))


def _check(deadline):
    if deadline is not None and monotonic() >= deadline:
        raise TimeoutError("Local speech deadline exceeded")


def recognize(samples, directory, deadline):
    _check(deadline)
    try:
        from vosk import KaldiRecognizer

        with MODEL_LOCK:
            _check(deadline)
            model = _load(directory)
        _check(deadline)
        decoder = KaldiRecognizer(model, 16000)
        decoder.AcceptWaveform(samples)
        result = decoder.FinalResult()
    except TimeoutError:
        raise
    except Exception as error:
        # Vosk uses plain Exception for native model/decoder errors.
        raise ValueError("Local speech unavailable. Check Vosk and the model directory.") from error
    _check(deadline)
    data = json.loads(result)
    text = data.get("text") if isinstance(data, dict) else None
    if not isinstance(text, str) or any(unicodedata.category(c).startswith("C") for c in text):
        raise ValueError("Invalid Vosk result")
    # Mandarin models insert spaces between words. Keep spaces in Latin text.
    return re.sub(r"(?<=[\u3400-\u9fff]) +(?=[\u3400-\u9fff])", "", text.strip())[:256]

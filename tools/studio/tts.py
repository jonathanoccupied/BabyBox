"""BabyBox TTS. Default local speech, never retry with a different provider."""
from functools import lru_cache
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import re
import subprocess
from threading import BoundedSemaphore, Lock
import wave


MAX_PCM = 640000  # device accepts 20 seconds, 16 kHz signed mono 16-bit little-endian
MAX_CHARS = 120
_PRESETS = {
    # Voice, words per minute, pitch, Piper length scale.
    'gentle': ('cmn+f3', '162', '54', 1.06),
    'bright': ('cmn+f4', '182', '66', .94),
    'calm': ('cmn+m3', '152', '43', 1.13),
}
_SLOTS = BoundedSemaphore(2)
_LOAD = Lock()
_DIGITS = str.maketrans('0123456789', '零一二三四五六七八九')


def provider():
    name = os.environ.get('BABYBOX_VOICE', 'espeak').strip().lower()
    if name not in ('espeak', 'piper', 'doubao'):
        raise ValueError('Unknown BABYBOX_VOICE')
    return name


def _run(command, data, limit):
    try:
        return subprocess.run(command, input=data, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                              timeout=limit, check=True).stdout
    except (OSError, subprocess.SubprocessError):
        raise RuntimeError(f'Offline speech unavailable: check {command[0]}') from None


def _espeak(text, preset):
    voice, speed, pitch, _ = preset
    return _run(['espeak-ng', '-b', '1', '-v', voice, '-s', speed, '-p', pitch,
                 '--stdin', '--stdout'], text.encode('utf-8'), 3)


@lru_cache(maxsize=1)
def _piper_model(path):
    """Verify both local files before loading. No downloader or g2pW sidecar."""
    from make_lessons import MODEL, METADATA
    config = Path(str(path)+'.json')
    try:
        if not path.is_absolute() or not path.is_file() or not config.is_file():
            raise RuntimeError('Mount a local Piper model and .onnx.json')
        if path.stat().st_size > 70000000 or config.stat().st_size > 65536:
            raise RuntimeError('Unexpected Piper file size')
        if sha256(path.read_bytes()).hexdigest() != MODEL or sha256(config.read_bytes()).hexdigest() != METADATA:
            raise RuntimeError('Use the verified zh_CN-chaowen-medium Piper model')
        import onnxruntime as ort
        import numpy as np
        from pypinyin import lazy_pinyin, Style
        options = ort.SessionOptions()
        options.inter_op_num_threads = 1
        options.intra_op_num_threads = 2
        session = ort.InferenceSession(str(path), sess_options=options, providers=['CPUExecutionProvider'])
        ids = json.loads(config.read_text(encoding='utf-8'))['phoneme_id_map']
        return session, ids, np, lazy_pinyin, Style.TONE3
    except (OSError, ImportError):
        raise RuntimeError('Install BabyBox local Piper dependencies and check the model mount') from None


def _tokens(words, ids):
    from make_lessons import phonemes
    units = ['^']
    for word in words:
        if re.fullmatch('[a-z]+[1-5]', word):
            parts = phonemes(word)
            if not all(part in ids for part in parts):
                raise ValueError('Unrecognized Mandarin syllable')
            units.extend(parts)
        elif word in '，。！？、：,.?!:；;':
            units.extend((word, '_'))
    if not any(item in ('1', '2', '3', '4', '5') for item in units):
        raise ValueError('Mandarin Piper requires Chinese text')
    return [ids[unit][0] for unit in (*units, '$')]


def _spoken(text):
    """Read small cardinal numbers naturally. Preserve serials and years as digits."""
    def number(match):
        digits = match.group().translate(_DIGITS)
        if len(digits) not in (2, 3) or digits[0] == '零':
            return digits
        hundreds = digits[0] + '百' if len(digits) == 3 else ''
        ones = digits[-1] if digits[-1] != '零' else ''
        if digits[-2] == '零':
            return hundreds + ('零' if ones else '') + ones
        tens = '' if not hundreds and digits[-2] == '一' else digits[-2]
        return hundreds + tens + '十' + ones

    spoken = re.sub('babybox', '贝比盒', text, flags=re.IGNORECASE)
    return re.sub('[0-9]+', number, spoken)


def _piper(text, preset):
    path = Path(os.environ.get('BABYBOX_PIPER_MODEL', '/run/xiaote/voice.onnx'))
    with _LOAD:
        session, ids, np, pinyin, style = _piper_model(path)
    spoken = _spoken(text)
    words = pinyin(spoken, style=style, neutral_tone_with_five=True,
                   tone_sandhi=True, errors=list)
    seq = _tokens(words, ids)
    audio, = session.run(None, {
        'input': np.array([seq], dtype=np.int64),
        'input_lengths': np.array([len(seq)], dtype=np.int64),
        'scales': np.float32([.35, preset[3], 0.]),
    })
    output = BytesIO()
    with wave.open(output, 'wb') as wav:
        wav.setparams((1, 2, 22050, 0, 'NONE', 'NONE'))
        wav.writeframes((np.clip(audio, -.94, .94)*32767).astype('<i2').tobytes())
    return output.getvalue()


def _local(engine, text):
    preset = _PRESETS.get(os.environ.get('BABYBOX_VOICE_PRESET', 'gentle'))
    if preset is None:
        raise ValueError('Unknown BABYBOX_VOICE_PRESET')
    audio = (_espeak if engine == 'espeak' else _piper)(text, preset)
    if audio[:4] != b'RIFF' or audio[8:12] != b'WAVE':
        raise ValueError('Expected local speech in WAV format')
    return _run(['ffmpeg', '-nostdin', '-v', 'error', '-protocol_whitelist', 'pipe',
                 '-f', 'wav', '-i', 'pipe:0', '-map', '0:a:0', '-t', '20.01',
                 '-f', 's16le', '-ar', '16000', '-ac', '1', 'pipe:1'], audio, 2)


def synthesize(text):
    """Return mono s16le at 16 kHz. Do not cache, log or export the text."""
    if (not isinstance(text, str) or not text.strip() or len(text) > MAX_CHARS or
            not text.isprintable() or '[[' in text or ']]' in text):
        raise ValueError('Invalid speech text')
    engine = provider()
    if not _SLOTS.acquire(blocking=False):
        raise RuntimeError('Speech engine busy')
    try:
        if engine == 'doubao':
            import voice
            pcm = voice.synthesize(text)
        else:
            pcm = _local(engine, text)
        if not isinstance(pcm, bytes) or not 0 < len(pcm) <= MAX_PCM or len(pcm) % 2:
            raise ValueError('Invalid or oversized speech audio')
        return pcm
    finally:
        _SLOTS.release()

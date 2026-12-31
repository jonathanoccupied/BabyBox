"""BabyBox TTS. Default local speech, never retry with a different provider."""
from dataclasses import dataclass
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
                 '--stdin', '--stdout'], _spoken(text).encode('utf-8'), 3)


@dataclass(frozen=True)
class PiperPack:
    path: Path
    model_digest: str
    config_digest: str


@dataclass(frozen=True)
class Speaker:
    pack: PiperPack
    sid: int
    name: str


def trusted_file(path, maximum, digest=None):
    if (not path.is_absolute() or path.is_symlink() or not path.is_file()
            or not 0 < path.stat().st_size <= maximum):
        raise ValueError("Missing or invalid voice file")
    with path.open("rb") as source:
        data = source.read(maximum+1)
    if len(data)>maximum or (digest and sha256(data).hexdigest()!=digest):
        raise ValueError("Unexpected voice fingerprint")
    return data


def piper_info(pack):
    raw = trusted_file(Path(str(pack.path)+'.json'),65536,pack.config_digest)
    info = json.loads(raw)
    rate = info["audio"]["sample_rate"]
    ids = info["phoneme_id_map"]
    count = info["num_speakers"]
    symbols = info["num_symbols"]
    if (info["language"]["code"]!="zh_CN" or info["phoneme_type"]!="pinyin"
            or type(rate) is not int or rate not in (16000,22050,24000)
            or type(count) is not int or not 1 <= count <= 1024
            or type(symbols) is not int or not 1 <= symbols <= 65536
            or not isinstance(ids,dict) or not set("^$_12345").issubset(ids)):
        raise ValueError("Unsupported Piper metadata")
    for group in ids.values():
        if not isinstance(group,list) or len(group)!=1 or type(group[0]) is not int or not 0<=group[0]<symbols:
            raise ValueError("Unsupported phoneme mapping")
    return ids,count,rate


@lru_cache(maxsize=1)
def _piper_model(pack):
    """Load verified bytes without resolving external weights or extra resources."""
    try:
        ids,count,rate = piper_info(pack)
        data = trusted_file(pack.path,96_000_000,pack.model_digest)
        import onnxruntime as ort
        import numpy as np
        from pypinyin import lazy_pinyin, Style
        options = ort.SessionOptions()
        options.inter_op_num_threads = 1
        options.intra_op_num_threads = 2
        options.log_severity_level = 4
        session = ort.InferenceSession(data,sess_options=options,providers=['CPUExecutionProvider'])
        signature = {"input":("tensor(int64)",2), "input_lengths":("tensor(int64)",1),
                     "scales":("tensor(float)",1)}
        if count>1:
            signature = {**signature,"sid":("tensor(int64)",1)}
        if ({arg.name:(arg.type,len(arg.shape)) for arg in session.get_inputs()}!=signature
                or [out.type for out in session.get_outputs()]!=["tensor(float)"]):
            raise ValueError("Unsupported Piper inputs or outputs")
        return session,ids,np,lazy_pinyin,Style.TONE3,rate,count
    except Exception as exc:
        # The native runtime also raises implementation-specific loader exceptions.
        raise RuntimeError("Check local Piper dependencies and model specification") from exc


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
        digits = match.translate(_DIGITS)
        if len(digits) not in (2, 3) or digits[0] == '零':
            return digits
        hundreds = digits[0] + '百' if len(digits) == 3 else ''
        ones = digits[-1] if digits[-1] != '零' else ''
        if digits[-2] == '零':
            return hundreds + ('零' if ones else '') + ones
        tens = '' if not hundreds and digits[-2] == '一' else digits[-2]
        return hundreds + tens + '十' + ones

    spoken = re.sub('babybox', '贝比盒', text, flags=re.IGNORECASE)
    standardized = spoken.translate(str.maketrans('０１２３４５６７８９％．', '0123456789%.'))

    def quantity(match):
        whole, fraction, percent = match.groups()
        decimal = '点' + fraction.translate(_DIGITS) if fraction else ''
        return ('百分之' if percent else '') + number(whole) + decimal

    return re.sub(r'([0-9]+)(?:\.([0-9]+))?(%?)', quantity, standardized)


def _piper(text, preset, speaker=None):
    from make_lessons import MODEL, METADATA
    path = Path(os.environ.get('BABYBOX_PIPER_MODEL', '/run/xiaote/voice.onnx'))
    pack = speaker.pack if speaker else PiperPack(path,MODEL,METADATA)
    with _LOAD:
        session,ids,np,pinyin,style,rate,count = _piper_model(pack)
    spoken = _spoken(text)
    words = pinyin(spoken, style=style, neutral_tone_with_five=True,
                   tone_sandhi=True, errors=list)
    seq = _tokens(words, ids)
    inputs = {
        'input': np.array([seq], dtype=np.int64),
        'input_lengths': np.array([len(seq)], dtype=np.int64),
        'scales': np.float32([.35, preset[3], 0.]),
    }
    if count>1:
        inputs = {**inputs,"sid":np.array([speaker.sid],dtype=np.int64)}
    try:
        audio, = session.run(None,inputs)
    except Exception as exc:
        raise RuntimeError("Piper inference failed") from exc
    if audio.size>rate*21 or not np.isfinite(audio).all():
        raise ValueError("Invalid Piper samples")
    output = BytesIO()
    with wave.open(output, 'wb') as wav:
        wav.setparams((1, 2, rate, 0, 'NONE', 'NONE'))
        wav.writeframes((np.clip(audio, -.94, .94)*32767).astype('<i2').tobytes())
    return output.getvalue()


def _local(engine, text, choice, speaker):
    preset = _PRESETS.get(choice)
    if preset is None:
        raise ValueError('Unknown BABYBOX_VOICE_PRESET')
    audio = _espeak(text,preset) if engine == "espeak" else _piper(text,preset,speaker)
    if audio[:4] != b'RIFF' or audio[8:12] != b'WAVE':
        raise ValueError('Expected local speech in WAV format')
    return _run(['ffmpeg', '-nostdin', '-v', 'error', '-protocol_whitelist', 'pipe',
                 '-f', 'wav', '-i', 'pipe:0', '-map', '0:a:0', '-t', '20.01',
                 '-f', 's16le', '-ar', '16000', '-ac', '1', 'pipe:1'], audio, 2)


def synthesize(text, *, preset=None, speaker=None):
    """Return mono s16le at 16 kHz. Do not cache, log or export the text."""
    if (not isinstance(text, str) or not text.strip() or len(text) > MAX_CHARS or
            not text.isprintable() or '[[' in text or ']]' in text):
        raise ValueError('Invalid speech text')
    engine = provider()
    if speaker is not None and engine != "piper":
        raise ValueError("Speaker selection requires Piper")
    if not _SLOTS.acquire(blocking=False):
        raise RuntimeError('Speech engine busy')
    try:
        if engine == 'doubao':
            if preset is not None:
                raise ValueError('Local preview cannot use cloud speech')
            import voice
            pcm = voice.synthesize(text)
        else:
            choice = preset if preset is not None else os.getenv('BABYBOX_VOICE_PRESET') or 'gentle'
            pcm = _local(engine, text, choice, speaker)
        if not isinstance(pcm, bytes) or not 0 < len(pcm) <= MAX_PCM or len(pcm) % 2:
            raise ValueError('Invalid or oversized speech audio')
        return pcm
    finally:
        _SLOTS.release()

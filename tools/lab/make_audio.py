"""Optional BabyBox lab asset workflow for an explicitly selected cloud voice."""
import argparse
from hashlib import sha256
from pathlib import Path
from struct import pack
import sys

import numpy as np
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from library.pack import save
from studio import voice


# Fixed public copy in lab/audio.h order. No microphone or account input.
CUES = (
    '想先玩哪个呀？',
    '让小球滚下去吧！',
    '放进水里试试。',
    '怎么让两边一样高呢？',
    '动动小兔，看影子。',
    '再放高一点试试。',
    '铃铛响啦！',
    '浮起来啦！',
    '沉到水底了。',
    '哪边高呀？',
    '哇，平衡啦！',
    '影子变大了！',
    '影子变小了！',
)
DING_INDEX = 6
RATE = 8000
LIMIT = 99000

# Standard IMA ADPCM step table and index adjustments, also in lab/audio.c.
STEPS = (
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34,
    37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
    173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
    658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
    2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
)
INDEX = (-1, -1, -1, -1, 2, 4, 6, 8)


def adpcm(pcm):
    predicted = index = 0
    result = bytearray(len(pcm) // 2)
    for i, sample in enumerate(pcm):
        step = STEPS[index]
        error = abs(int(sample) - predicted)
        delta = step >> 3
        nibble = 8 if sample < predicted else 0
        for bit in (4, 2, 1):
            if error >= step:
                error -= step
                delta += step
                nibble |= bit
            step >>= 1
        predicted = max(-32768, min(32767, predicted + (-delta if nibble & 8 else delta)))
        index = max(0, min(88, index + INDEX[nibble & 7]))
        result[i // 2] |= nibble << (4 * (i % 2))
    return pack('<H', len(result)) + result


def ding():
    # One impact with inharmonic, exponentially decaying metal resonances.
    t = np.arange(3520) / RATE
    modes = ((1100, .36, 8), (1742, .15, 10), (2890, .13, 16), (3413, .08, 42))
    return (1 - np.exp(-1100*t)) * sum(
        gain*np.exp(-decay*t)*np.sin(2*np.pi*hz*t) for hz, gain, decay in modes)


def prepare(raw):
    """Convert Studio mono 16 kHz s16le to the 8 kHz device bank."""
    if not 16000 <= len(raw) <= 192000 or len(raw) % 2:
        raise ValueError('Invalid speaker PCM length')
    pcm = np.frombuffer(raw, dtype='<i2').astype(np.float64) / 32768.
    pcm = resample_poly(pcm, 1, 2)
    active = np.flatnonzero(abs(pcm) > .008)
    if not len(active):
        raise ValueError('No speech')
    # Keep unvoiced consonants and the tail. Do not cut internal pauses.
    phrase = pcm[max(0, active[0]-400):active[-1]+560]
    if not 4400 <= len(phrase) <= 32000:
        raise ValueError('Speech must last 0.55 to 4 seconds')
    gain = min(.085 / np.sqrt(np.mean(phrase**2)), .76 / max(abs(phrase)))
    phrase = phrase * gain
    phrase[:64] *= np.linspace(0, 1, 64)
    phrase[-96:] *= np.linspace(1, 0, 96)
    return phrase


def recorded(cache, text, generate):
    name = sha256((voice.SPEAKER + text).encode()).hexdigest() + '.pcm'
    path = cache / name
    if path.is_file():
        return prepare(path.read_bytes())
    if not generate:
        raise FileNotFoundError('Missing local speech in cache')
    raw = voice.synthesize(text)
    phrase = prepare(raw)
    save(path, raw)
    return phrase


def encode(cache, text, generate, bell, *, compact=False):
    phrase = recorded(cache, text, generate)
    if bell:
        chime = ding()*.60
        if compact:
            # Give the extra words room without speeding up the child’s name.
            chime = chime[:2400]
            chime[-240:] *= np.linspace(1, 0, 240)
        phrase = np.concatenate((chime, phrase))
    if len(phrase) > 32000:
        raise ValueError('Voice exceeds the four-second playback limit')
    if len(phrase) % 2:
        phrase = np.append(phrase, 0.)
    return adpcm(np.rint(phrase*32767).astype(np.int32).tolist())


def build(cache, output, *, generate=False):
    result = b'LA01' + b''.join(encode(cache, text, generate, i == DING_INDEX)
                                for i, text in enumerate(CUES))
    if len(result) > LIMIT:
        raise ValueError(f'Lab audio exceeds budget at {len(result)} bytes')
    save(output, result)


def personal(local, *, generate=False):
    source = local/'lab-lines.txt'
    if source.is_symlink() or source.stat().st_size > 512:
        raise ValueError('Invalid local speech file')
    lines = [s.strip() for s in source.read_text(encoding='utf-8').splitlines()]
    if len(lines)!=3 or any(not s or len(s)>24 or not s.isprintable() for s in lines):
        raise ValueError('Expected three short lines for welcome, bell and balance')
    result = b''.join(encode(local/'lab-speech', text, generate, i==1, compact=True)
                      for i, text in enumerate(lines))
    save(local/'lab-extra.bin', result)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--synthesize', action='store_true',
                        help='Use the metered Doubao API for missing lines only')
    parser.add_argument('--personal', action='store_true', help='Build only the private extension')
    args = parser.parse_args()
    if args.personal:
        personal(ROOT/'build-local', generate=args.synthesize)
    else:
        build(ROOT/'build-local/lab-speech', ROOT/'media/lab.bin', generate=args.synthesize)

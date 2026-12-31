"""Stage stroke data and optionally reproduce the historical Piper bank. See LESSONS.md."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED


ROOT = Path(__file__).with_name('lesson_assets')
NOTICE = ('# 2026-12-31 | hanzi-writer-data 2.0.1 | Copyright (C) 1999 Arphic Technology Co., Ltd.\n'
          '# Selected glyphs, medians only, top-left origin, uint8 coordinates. See ARPHICPL.TXT.\n')
MODEL = '83a5268616ad0aa2d3e2b67158824b5e23b24e0973473ce28859c059457b824e'
METADATA = '48477042ba5f07dc1f10ac535a25f21bb6a0f9c40581d2f6d0ce5f51a1d347a6'


def coordinate(value):
    return max(0, min(255, round(value * 255 / 1024)))


def stroke(line):
    points = [(coordinate(x), coordinate(900-y)) for x, y in line]
    if not 2 <= len(points) <= 255:
        raise ValueError('Invalid stroke length')
    return bytes([len(points)]) + bytes(n for p in points for n in p)


def glyph(source, term):
    medians = json.loads((source / f'{term}.json').read_text())['medians']
    if not 1 <= len(medians) <= 40:
        raise ValueError(f'Invalid stroke count {term}')
    return (bytes([len(medians)]) + b''.join(map(stroke, medians))).hex()


def phonemes(syllable):
    """Piper Mandarin uses one pad per syllable, not per phoneme."""
    match = re.fullmatch(r'(zh|ch|sh|[bpmfdtnlgkhjqxrzcsyw])?([a-z]+)([1-5])', syllable)
    if not match:
        raise ValueError(f'Invalid syllable: {syllable}')
    initial, final, tone = match.groups()
    return initial or 'Ø', final.replace('ve', 'ue'), tone, '_'


def mulaw(pcm):
    """Normalize peaks, leaving headroom, then encode 8 kHz G.711 mu-law."""
    import numpy as np
    if not 800 <= len(pcm) <= 32000 or np.max(np.abs(pcm)) < .02:
        raise ValueError('Missing or invalid speech')
    samples = (pcm * (23200 / np.max(np.abs(pcm)))).astype(np.int32)
    biased = np.abs(samples) + 132
    exponent = np.floor(np.log2(biased)).astype(np.int32) - 7
    fraction = (biased >> (exponent + 3)) & 15
    values = ((samples < 0) * 128) + (exponent << 4) + fraction
    return (255 - values).astype(np.uint8).tobytes()


def trim(pcm):
    """Remove warm-up context at the pause, keeping the consonant onset."""
    import numpy as np
    start = int(np.argmax(np.abs(pcm) > .03))
    if not 1400 < start < 4000:
        raise ValueError('Unexpected onset of carrier phrase')
    power = np.convolve(pcm*pcm, np.ones(250), mode='same')
    left, right = start + 3840, start + 6320
    cut = left + np.argmin(power[left:right])
    active = np.flatnonzero(power[cut:] > .025)
    if not len(active) or power[cut] > .3:
        raise ValueError('No clean pause in pronunciation')
    return pcm[cut+max(0, active[0]-500):cut+active[-1]+640]


def load_model(folder):
    # Reuse the private installation created by tools/models.py without copying
    # model weights into source control. Historical build caches remain valid.
    if (folder / 'voice.onnx').exists():
        model, config = folder / 'voice.onnx', folder / 'voice.onnx.json'
    else:
        model, config = folder / 'chaowen.onnx', folder / 'model.json'
    for path, expected in ((model, MODEL), (config, METADATA)):
        if sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f'Unexpected SHA-256: {path}')
    import onnxruntime as ort
    options = ort.SessionOptions()
    options.inter_op_num_threads = 1
    options.intra_op_num_threads = 2
    session = ort.InferenceSession(str(model), sess_options=options, providers=['CPUExecutionProvider'])
    symbols = json.loads(config.read_text())['phoneme_id_map']
    return session, symbols


def synth(tokens, model, speed):
    import numpy as np
    from scipy.signal import resample_poly
    session, symbols = model
    ids = [symbols[token][0] for token in tokens]
    result, = session.run(None, {
        'input': np.array([ids], dtype=np.int64),
        'input_lengths': np.array([len(ids)], dtype=np.int64),
        'scales': np.float32([.35, speed, 0.]),
    })
    return resample_poly(result.reshape(-1), 160, 441)


def prompt(reading, model, length_scale=1.15):
    """Full prompt as raw 8 kHz mu-law. Example reading: ni3 hao3 ， bao3 bei4 ！"""
    import numpy as np
    tokens = ['^']
    for syllable in reading.split():
        if syllable in '，。！？、：':
            tokens.extend([syllable, '_'])
        else:
            tokens.extend(phonemes(syllable))
    pcm = synth([*tokens, '$'], model, length_scale)
    active = np.flatnonzero(np.abs(pcm) > .012)
    if not len(active):
        raise ValueError('No speech')
    return mulaw(pcm[max(0, active[0]-600):active[-1]+760])


def pronounce(reading, model):
    # The model may drop initial consonants on isolated syllables. Synthesize
    # them as a short utterance after 来读, then keep only the target itself.
    units = [part for syl in reading.split() for part in phonemes(syl)]
    tokens = ['^', *phonemes('lai2'), *phonemes('du2'), '，', '_', *units, '。', '_', '$']
    # Slow down isolated initials that can merge with the carrier vowel.
    scale = {'ma2': 1.45, 'leng2': 1.42}.get(reading, 1.34)
    for rate in (scale, 1.46, 1.42, 1.29):
        try:
            data = mulaw(trim(synth(tokens, model, rate)))
        except ValueError:
            continue
        if len(data) >= 2000:
            return data
    raise ValueError(f'Check pronunciation manually: {reading}')


def build(folder, output, *, legacy_piper=False):
    lines = (ROOT / 'readings.tsv').read_text(encoding='utf-8').splitlines()
    readings = dict(line.split('\t') for line in lines)
    medians = ''.join(f'{term}\t{glyph(folder/"package", term)}\n'
                      for term in readings if len(term) == 1)
    output.mkdir(parents=True, exist_ok=True)
    (output / 'medians.tsv').write_text(NOTICE + medians, encoding='utf-8')
    if not legacy_piper:
        return
    model = load_model(folder)
    with ZipFile(output / 'voice.zip.tmp', 'w') as bank:
        for reading in sorted(set(readings.values())):
            bank.writestr(ZipInfo(reading), pronounce(reading, model), compress_type=ZIP_DEFLATED)
    (output / 'voice.zip.tmp').replace(output / 'voice.zip')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--legacy-piper', action='store_true')
    args = parser.parse_args()
    build(args.folder, ROOT.parents[2]/'build-local/reading/legacy', legacy_piper=args.legacy_piper)

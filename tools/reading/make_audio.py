"""Stage BabyBox RE01 and Studio voice.zip from cached Doubao audio."""
import argparse
from contextlib import nullcontext
from dataclasses import dataclass
from hashlib import sha256
from heapq import nlargest
from io import BytesIO
from pathlib import Path
from struct import pack
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

import numpy as np
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from library.pack import save
from studio import lessons, voice
from studio.make_lessons import mulaw

STARTER = tuple('鱼山小兔猫水日月鸟')
# Wire order in reading/game.c. The first four cues precede a separate word.
PHRASES = (
    '请你找一找，', '哪个是，', '这是，', '再找找，',
    '找到了，真棒！', '你看得真仔细！', '对啦，一起写一写。', '一下就认出来啦！',
    '又试了一次，找到了！', '你没放弃，真好！', '这次找对啦！',
    '三颗星，休息一下吧。', '点一下，听我读。',
)
BUDGET = 240000
LOCAL = ROOT/'build-local'


@dataclass(frozen=True)
class Item:
    key: str
    text: str
    terms: tuple[str, ...] = ()

    @property
    def filename(self):
        # A corrected reading or changed speaker must invalidate the cache.
        source = '\0'.join((voice.SPEAKER, self.text, self.key))
        return sha256(source.encode('utf-8')).hexdigest() + '.pcm'


def groups():
    result = {}
    for term in lessons.ITEMS:
        result.setdefault(lessons.reading(term), []).append(term)
    return result


# For an isolated polyphone, use an unambiguous course homophone with the
# identical tone. Phrases retain their full context. Never send an example or
# any text from outside the reviewed course and fixed prompts.
REPRESENTATIVES = frozenset('常枝梅兜证芬众幸招形达鹰甘节细厂善惯怯哲触钓撑雹胜德匠层沾蕾烟')


def representative(terms):
    return next((term for term in terms if term in REPRESENTATIVES), terms[0])


def plan(course=False):
    """Select a fixed representative for each *whole* pronunciation."""
    readings = groups()
    initial = {lessons.reading(term): term for term in STARTER}
    if len(initial) != len(STARTER) or tuple(lessons.ITEMS)[:len(STARTER)] != STARTER:
        raise ValueError('Check the nine introductory readings and their order')
    items = [Item(key, term, tuple(readings[key])) for key, term in initial.items()]
    items.extend(Item(f'cue-{i:02d}', text) for i, text in enumerate(PHRASES))
    if course:
        items.extend(Item(key, representative(terms), tuple(terms))
                     for key, terms in readings.items() if key not in initial)
    return items


def encode(raw):
    """Trim outer pauses while retaining short isolated syllables and final sounds."""
    if not 3200 <= len(raw) <= 192000 or len(raw) % 2:
        raise ValueError('Expected 16 kHz mono s16le')
    pcm = np.frombuffer(raw, dtype='<i2').astype(np.float64) / 32768.
    pcm = resample_poly(pcm, 1, 2)
    active = np.flatnonzero(abs(pcm) > .008)
    if not len(active) or active[-1] - active[0] < 800:
        raise ValueError('Missing or too short speech')
    part = pcm[max(0, active[0]-400):active[-1]+560].copy()
    part[:64] *= np.linspace(0, 1, 64)
    part[-96:] *= np.linspace(1, 0, 96)
    data = mulaw(part)
    if len(set(data)) < 60:
        raise ValueError('Check invalid speech')
    return data


def recordings(cache, items, allowance):
    result = {}
    missing = []
    for item in items:
        path = cache/item.filename
        if path.is_symlink():
            raise ValueError('Unexpected symlink in speech cache')
        if path.is_file():
            if path.stat().st_size > 192000:
                raise ValueError(f'Oversized speech file: {item.key}')
            result[item.key] = encode(path.read_bytes())
        elif path.exists():
            raise ValueError(f'Invalid file in speech cache: {item.key}')
        else:
            missing.append(item)
    # Validate all existing files before spending even one request.
    if allowance and missing:
        cache.mkdir(parents=True, exist_ok=True)
        for item in missing[:allowance]:
            raw = voice.synthesize(item.text)
            result[item.key] = encode(raw)
            save(cache/item.filename, raw)
    if len(missing) > allowance:
        raise FileNotFoundError(f'{len(missing)-allowance} recordings still missing from local cache')
    return result


def archive(samples, course):
    """An introductory build retains the previous studio voices for later lessons."""
    buffer = BytesIO()
    fallback = nullcontext() if course else ZipFile(lessons.ASSETS/'voice.zip')
    with fallback as previous, ZipFile(buffer, 'w') as bank:
        for key in groups():
            data = samples[key] if key in samples else lessons.recording(previous, key)
            bank.writestr(ZipInfo(key), data, compress_type=ZIP_DEFLATED)
        # reading_pcm joins "this is", distractor, "try again" and target
        # with three 100 ms pauses. Check all future decks, not just the starter.
        longest = nlargest(2, (entry.file_size for entry in bank.infolist()))
        retry = sum(longest) + len(samples['cue-02']) + len(samples['cue-03']) + 3*800
        if retry > 80000:
            raise ValueError(f'Joined retry exceeds 10 seconds at {retry} samples')
    return buffer


def build(cache, output, *, course=False, synthesize=False, max_new=None, max_bytes=BUDGET):
    items = plan(course)
    if synthesize is True:
        if type(max_new) is not int or not 1 <= max_new <= len(items):
            raise ValueError(f'--synthesize requires --max-new between 1 and {len(items)}')
    elif synthesize is not False or max_new is not None:
        raise ValueError('--max-new requires --synthesize')
    if not 1 <= max_bytes <= 300000:
        raise ValueError('Invalid byte budget')
    samples = recordings(cache, items, max_new or 0)
    bank = archive(samples, course)
    initial = lessons.pack(STARTER, voice_bank=bank)
    data = pack('<4sI', b'RE01', len(initial)) + initial
    for i in range(len(PHRASES)):
        cue = samples[f'cue-{i:02d}']
        data += pack('<I', len(cue)) + cue
    if len(data) > max_bytes:
        raise ValueError(f'Pack exceeds {max_bytes} byte budget at {len(data)} bytes')
    rows = ['reading\tspoken\tcourse_terms\tcache_16k_s16le\tbytes_8k_mulaw\n']
    rows.extend(f'{i.key}\t{i.text}\t{" ".join(i.terms)}\t{i.filename}\t{len(samples[i.key])}\n'
                for i in items)
    save(output/'voice.zip', bank.getvalue())
    save(output/'reading.bin', data)
    save(output/'review.tsv', ''.join(rows).encode('utf-8'))
    return len(data)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--cache', type=Path, default=LOCAL/'reading-speech')
    parser.add_argument('--course', action='store_true', help='Cover all distinct course readings')
    parser.add_argument('--max-bytes', type=int, default=BUDGET, help='RE01 size budget')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--plan', action='store_true', help='Count missing files without any writes')
    mode.add_argument('--synthesize', action='store_true', help='Use the metered Doubao API')
    parser.add_argument('--max-new', type=int, help='Required cap on requests for this run')
    args = parser.parse_args(argv)
    if args.plan:
        if args.max_new is not None:
            parser.error('--max-new requires --synthesize')
        items = plan(args.course)
        missing = sum(not (args.cache/item.filename).is_file() for item in items)
        print(f'{len(items)} planned, {missing} missing')
        return
    output = LOCAL/'reading'/('course' if args.course else 'starter')
    try:
        size = build(args.cache, output, course=args.course, synthesize=args.synthesize,
                     max_new=args.max_new, max_bytes=args.max_bytes)
    except (ValueError, OSError) as error:
        parser.error(str(error))
    print(f'Staged {size} bytes of RE01 and a complete voice.zip in {output}')


if __name__ == '__main__':
    main()

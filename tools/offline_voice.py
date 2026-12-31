"""Build BabyBox's Mandarin starter, lessons, experiment cues, stories and prompts locally."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
from struct import pack
import subprocess
import tempfile
import zlib
from lab.hints import HINTS
from lab.story_lines import STORY_LINES
from zipfile import ZipFile

import numpy as np
from scipy.signal import resample_poly

from lab import make_audio as lab
from library import pack as library, train
from reading import make_audio as reading
from studio import make_lessons as piper


ROOT = Path(__file__).resolve().parents[1]
EXPLORERS = tuple("大云雨星风光草花树叶虫木")
ATLAS = ROOT/'components/app_hello/reading/pictures.bin'
BANK = Path('tools/studio/lesson_assets/voice.zip')
RECEIPT = Path('tools/offline_voice.json')
FONT = ROOT/'components/app_hello/captions/zh24.bin'
# Optional acceleration for a known offline Piper build predating the cang2 fix.
BASE_PIPER = '1ebc800bd9f48026689a38aef7ab6ba68d94e349fae7e330dca0d3c28e5c6957'

# Curated tone sequences avoid network phonemizers and keep repeated characters clear.
PROMPTS = {
    'start': 'ni2 hao3 ya5 ， wo3 shi4 xiao3 te4 。 jiao4 jiao5 wo3 ， huo4 zhe3 dian2 dian3 xiao3 xiong2 ba5 。',
    'bear': 'wo3 zai4 ya5 ， xiang3 gen1 wo3 shuo1 shen2 me5 ya5 ？',
    'music': 'yi4 qi3 ting1 ge1 ba5 。',
    'video': 'hao3 ya5 ， lai2 kan4 kan5 ba5 。',
    'listen': 'wo3 men5 lai2 ting1 ting5 xiao2 xiao3 de5 sheng1 yin1 ba5 。',
    'record': 'ting1 dao4 di1 de5 yi4 sheng1 jiu4 ke2 yi3 shuo1 la5 。',
    'replay': 'lu4 hao3 la5 ， ting1 ting5 kan4 。',
    'empty': 'wo3 mei2 ting1 qing1 ne5 ， dian3 yi2 xia4 mai4 ke4 feng1 ， zai4 shi4 yi5 shi4 ba5 。',
    'storage': 'mei2 neng2 cun2 xia4 lai2 。 qing3 da4 ren2 lai2 bang1 mang2 ba5 。',
    'missing': 'ai1 ya1 ， mei2 fang4 chu1 lai2 。 huan4 yi2 ge4 shi4 shi5 ba5 。',
    'nomatch': 'wo3 mei2 zhao3 dao4 ， huan4 yi2 ge4 hao3 bu5 hao3 ？',
    'clarify': 'you2 hao3 ji3 ge4 ne5 ， zai4 gen1 wo3 shuo1 shuo5 ， shi4 na3 yi2 ge4 ya5 ？',
    'star': 'ye4 kong1 li3 ， you3 ke1 xiao3 xing1 xing5 。 ta1 zha3 zha5 yan3 jing5 ， qing1 qing1 de5 shuo1 ， wan3 an1 。',
}
LAB = (
    'xiang3 xian1 wan2 na3 ge5 ya5 ？', 'rang4 xiao3 qiu2 gun3 xia4 qu4 ba5 ！',
    'fang4 jin4 shui2 li3 shi4 shi5 。', 'zen3 me5 rang4 liang3 bian1 yi2 yang4 gao1 ne5 ？',
    'dong4 dong5 xiao3 tu4 ， kan4 ying3 zi5 。', 'zai4 fang4 gao1 yi4 dian3 shi4 shi5 。',
    'ling2 dang5 xiang3 la5 ！', 'fu2 qi3 lai2 la5 ！', 'chen2 dao4 shui2 di3 le5 。',
    'na3 bian1 gao1 ya5 ？', 'wa1 ， ping2 heng2 la5 ！', 'ying3 zi5 bian4 da4 le5 ！',
    'ying3 zi5 bian4 xiao3 le5 ！',
)
LESSON = (
    'qing2 ni3 zhao3 yi5 zhao3 ，', 'na3 ge5 shi4 ，', 'zhe4 shi4 ，', 'zai4 zhao2 zhao3 ，',
    'zhao3 dao4 le5 ， zhen1 bang4 ！', 'ni3 kan4 de5 zhen1 zi3 xi4 ！',
    'dui4 la5 ， yi4 qi3 xie3 yi5 xie3 。', 'yi2 xia4 jiu4 ren4 chu1 lai2 la5 ！',
    'you4 shi4 le5 yi2 ci4 ， zhao3 dao4 le5 ！', 'ni3 mei2 fang4 qi4 ， zhen1 hao3 ！',
    'zhe4 ci4 zhao3 dui4 la5 ！', 'san1 ke1 xing1 ， xiu1 xi5 yi2 xia4 ba5 。',
    'dian3 yi2 xia4 ， ting1 wo3 du2 。',
)


def render(model, words, *, length_scale=1.10):
    """Return trimmed 16 kHz mono speech from the verified local 22.05 kHz model."""
    if not model or not words:
        raise ValueError('Missing Piper model or sentence')
    seq = [item for word in words.split()
           for item in ((word, '_') if word in '，。！？、：' else piper.phonemes(word))]
    native = piper.synth(['^', *seq, '$'], model, length_scale)
    active = np.flatnonzero(abs(native) > .012)
    if not len(active):
        raise ValueError('Empty speech')
    part = native[max(0, active[0]-510):active[-1]+680]
    samples = resample_poly(part, 2, 1)
    gain = min(.095 / np.sqrt(np.mean(samples**2)), .76 / max(abs(samples)))
    return np.rint(samples * gain * 32767).astype('<i2').tobytes()


def compressed(pcm):
    return subprocess.run(
        ['ffmpeg', '-v', 'error', '-nostdin', '-f', 's16le', '-ar', '16000', '-ac', '1',
         '-i', 'pipe:0', '-map_metadata', '-1', '-bitexact', '-b:a', '64k', '-f', 'mp3', 'pipe:1'],
        input=pcm, stdout=subprocess.PIPE, check=True, timeout=15).stdout


def prompt_files(model):
    for name, words in PROMPTS.items():
        samples = render(model, words)
        if name == 'record':
            t = np.arange(3200) / 16000
            tone = 6200 * np.sin(2*np.pi*790*t) * np.sin(np.pi*t/.2)
            samples += bytes(3200) + tone.astype('<i2').tobytes()
        folder = 'voices' if name == 'star' else 'prompts'
        yield Path(f'media/{folder}/{name}.mp3'), compressed(samples)
    yield Path('media/music/train.mp3'), compressed(train.effects())


def cue_bank(model, magic, lines, length_scale):
    """Store individually checksummed length-prefixed 8 kHz IMA ADPCM cues."""
    result = bytearray(magic)
    for words in lines:
        samples = lab.prepare(render(model, words, length_scale=length_scale))
        even = np.pad(samples, (0, len(samples) % 2))
        cue = lab.adpcm(np.rint(even*32767).astype(np.int32).tolist())
        result.extend(cue + pack('<I', zlib.crc32(cue)))
    return bytes(result)


def hint_bank(model):
    lines = (words + ' 。' for _, _, words in HINTS)
    return library.check_hints(cue_bank(model, b'LH01', lines, 1.10))


def story_bank(model):
    lines = (words for _, words in STORY_LINES)
    # Preserve the pauses between choices, using Piper's duration control rather than trimming.
    return library.check_story(cue_bank(model, b'ST01', lines, .96))


def lab_bank(model):
    def cue(index, words):
        samples = lab.prepare(render(model, words))
        if index == lab.DING_INDEX:
            samples = np.concatenate((lab.ding()*.60, samples))
        if len(samples) > 32000:
            raise ValueError('Experiment cue too long')
        even = np.pad(samples, (0, len(samples) % 2))
        return lab.adpcm(np.rint(even*32767).astype(np.int32).tolist())
    result = b'LA01' + b''.join(cue(i, words) for i, words in enumerate(LAB))
    if len(result) > lab.LIMIT:
        raise ValueError('Experiment cues exceed partition budget')
    return result


def previous_samples(path):
    if path is None:
        return {}
    if digest(path) != BASE_PIPER:
        raise ValueError('Only the original offline Piper bank can be reused')
    with ZipFile(path) as source:
        return {key: reading.lessons.recording(source, key) for key in source.namelist()}


def pronounce(key, model):
    # The 来读 carrier and the vowel in 娃 can merge without a clean boundary.
    # Recording this one word as a complete phrase avoids cutting its onset.
    if key == 'wa2':
        return piper.prompt('wa2 。', model, 1.49)
    return piper.pronounce(key, model)


def reading_files(model, bootstrap):
    previous = previous_samples(bootstrap)
    voices = {key: previous[key] if key in previous else pronounce(key, model)
              for key in reading.groups()}
    cues = {f'cue-{i:02d}': piper.prompt(words, model) for i, words in enumerate(LESSON)}
    bank = reading.archive({**voices, **cues}, True)
    first = reading.lessons.pack(reading.STARTER, voice_bank=bank)
    deck = (pack('<4sI', b'RE01', len(first)) + first +
            b''.join(pack('<I', len(v)) + v for v in cues.values()))
    if len(deck) > reading.BUDGET:
        raise ValueError('Starter exceeds partition budget')
    extra = reading.lessons.pack(EXPLORERS, voice_bank=bank)
    return {BANK: bank.getvalue(), Path('media/reading.bin'): deck, Path('media/explore.bin'): extra}


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def receipt(files, bootstrap):
    values = {str(key): sha256(data).hexdigest() for key, data in files.items()}
    return (json.dumps({
        'voice': 'Piper zh_CN-chaowen-medium', 'model_sha256': piper.MODEL,
        'metadata_sha256': piper.METADATA, 'prior_piper_sha256': BASE_PIPER if bootstrap else None,
        'effects': 'tools/library/train.py effects() and tools/lab/make_audio.py ding()',
        'sha256': values,
    }, indent=2, sort_keys=True)+'\n').encode()


def verify(root):
    manifest = json.loads((root/RECEIPT).read_text())
    found = {str(p.relative_to(root)): digest(p) for p in (root/'media').rglob('*') if p.is_file()}
    if manifest['sha256'] != {**found, str(BANK): digest(root/BANK)}:
        raise ValueError('Offline resource inventory or fingerprint mismatch')
    library.check_hints((root/'media/hints.bin').read_bytes())
    library.check_story((root/'media/story.bin').read_bytes())
    if (root/'media/lab.bin').read_bytes()[:4] != b'LA01':
        raise ValueError('Use only unpersonalized public audio')
    with ZipFile(root/BANK) as bank:
        if set(bank.namelist()) != set(reading.groups()) or bank.testzip():
            raise ValueError('Invalid lesson bank')
    extra = reading.lessons.pack(EXPLORERS, voice_bank=root/BANK)
    if (root/'media/explore.bin').read_bytes() != extra:
        raise ValueError('Exploration pack does not match Studio')
    deck = reading.lessons.pack(reading.STARTER, voice_bank=root/BANK)
    if not (root/'media/reading.bin').read_bytes().startswith(pack('<4sI', b'RE01', len(deck))+deck):
        raise ValueError('Starter does not match Studio')


def build(folder, dest, bootstrap=None):
    model = piper.load_model(folder)
    files = {**dict(prompt_files(model)), Path('media/lab.bin'): lab_bank(model),
             Path('media/hints.bin'): hint_bank(model), **reading_files(model, bootstrap),
             Path('media/story.bin'): story_bank(model)}
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        for filename, data in files.items():
            library.save(stage/filename, data)
        library.save(stage/RECEIPT, receipt(files, bootstrap))
        verify(stage)
        if library.main(['--font', str(FONT), '--atlas', str(ATLAS), '--media', str(stage/'media'),
                         '--output', str(stage/'library.bin')]):
            raise ValueError('Fix media size before applying the voice pack')
        for filename in (*files, RECEIPT):
            library.save(dest/filename, (stage/filename).read_bytes())


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--model-dir', type=Path, help='Private directory prepared by tools/models.py --piper')
    parser.add_argument('--reuse-bank', type=Path, help='Optional known offline bootstrap bank')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--verify', action='store_true')
    mode.add_argument('--apply', action='store_true', help='Replace tracked audio after validation')
    args = parser.parse_args(argv)
    if args.verify:
        verify(ROOT)
        print('Verified BabyBox media and Studio lesson bank.')
    elif args.model_dir:
        output = ROOT if args.apply else ROOT/'build-local/offline-voice'
        build(args.model_dir, output, args.reuse_bank)
        print(f'Completed offline generation in {output}')
    else:
        parser.error('choose --verify or --model-dir')


if __name__ == '__main__':
    main()

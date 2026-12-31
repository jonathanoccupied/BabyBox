"""Offline Mandarin cards. Only trusted course assets are read at startup."""
from pathlib import Path
import re
from struct import Struct
from zipfile import ZipFile


ASSETS = Path(__file__).with_name('lesson_assets')
HEADER = Struct('<4sI')
ENTRY = Struct('<16sII')


def _load_course():
    items = {}
    for line in (ASSETS / 'course.tsv').read_text(encoding='utf-8').splitlines():
        term, stage, theme, example = line.split('\t')
        if (not re.fullmatch('[一-鿿]{1,4}', term) or term in items or term not in example or
                not stage or not theme or len(term) > 1 and any(ch not in items for ch in term)):
            raise ValueError(f'Invalid lesson: {term}')
        items[term] = dict(stage=stage, theme=theme, example=example)
    return items


def _load_strokes():
    lines = (ASSETS / 'medians.tsv').read_text(encoding='utf-8').splitlines()
    return {ch: bytes.fromhex(raw) for ch, raw in
            (line.split('\t') for line in lines if not line.startswith('#'))}


ITEMS = _load_course()
_STROKES = _load_strokes()


def _load_readings():
    readings = {}
    for line in (ASSETS / 'readings.tsv').read_text(encoding='utf-8').splitlines():
        term, phonetic = line.split('\t')
        syllables = phonetic.split(' ')
        if (term in readings or len(syllables) != len(term) or
                any(not re.fullmatch('[a-z]+[1-5]', syl) for syl in syllables)):
            raise ValueError(f'Invalid reading: {term}')
        readings[term] = phonetic
    return readings


_READINGS = _load_readings()


if _READINGS.keys() != ITEMS.keys() or _STROKES.keys() != {t for t in ITEMS if len(t) == 1}:
    raise ValueError('Lesson asset keys do not match the course')


def reading(term: str) -> str:
    """Stable comparison key for excluding homophones from a question."""
    return _READINGS.get(term, term)


def _card(term, voice, review):
    strokes = b''.join(_STROKES[ch] for ch in term)
    if not 0 < len(strokes) <= 16384 or not 800 <= len(voice) <= 32000:
        raise ValueError(f'Invalid card asset: {term}')
    field = term.encode().ljust(15, b"\x00") + bytes([review])
    return ENTRY.pack(field, len(strokes), len(voice)) + strokes + voice


def recording(bank, key):
    """Both the original and Doubao archives index raw 8 kHz μ-law by reading."""
    try:
        entry = bank.getinfo(key)
    except KeyError as error:
        raise ValueError(f'Missing voice: {key}') from error
    if not 800 <= entry.file_size <= 32000:
        raise ValueError(f'Invalid voice length: {key}')
    return bank.read(entry)


def pack(terms: list[str], *, reviews=(), voice_bank=None) -> bytes:
    """Ordered HZ01. The offline builder can verify a staged bank before promotion."""
    if (not isinstance(terms, (list, tuple)) or not 3 <= len(terms) <= 12 or
            not all(isinstance(term, str) and term in ITEMS for term in terms) or
            len(set(terms)) != len(terms)):
        raise ValueError('Choose 3–12 distinct known terms')
    with ZipFile(ASSETS / 'voice.zip' if voice_bank is None else voice_bank) as bank:
        return HEADER.pack(b'HZ01', len(terms)) + b''.join(
            _card(term, recording(bank, _READINGS[term]), term in reviews) for term in terms)

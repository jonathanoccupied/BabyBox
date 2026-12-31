"""Read the exact same HZ01 wire bytes consumed by the native game."""
from io import BytesIO
from pathlib import Path
import struct
from zipfile import ZipFile
import unittest

from lessons import ITEMS, pack, reading


def unpack(data):
    magic, count = struct.unpack_from('<4sI', data)
    assert magic == b'HZ01'
    at = 8
    for _ in range(count):
        raw, length, duration = struct.unpack_from('<16sII', data, at)
        term = raw.rstrip(b'\x00').decode()
        assert raw == term.encode().ljust(16, b'\x00')
        at += 24
        end = at + length
        glyphs = []
        for char in term:
            count = data[at]
            assert 1 <= count <= 40, char
            at += 1
            strokes = []
            for _ in range(count):
                points = data[at]
                assert 2 <= points <= 255, char
                at += 1
                stroke = data[at:at + 2 * points]
                assert len(stroke) == 2 * points
                strokes.append(stroke)
                at += len(stroke)
            glyphs.append(strokes)
        assert at == end, term
        voice = data[end:end + duration]
        assert 800 <= len(voice) == duration <= 32000, term
        assert len(set(voice)) >= 30, term
        at += duration
        yield term, glyphs, voice
    assert at == len(data)


class Course(unittest.TestCase):
    def test_offline_and_studio_speak_the_same_words(self):
        src = (Path(__file__).resolve().parents[2]/'media/reading.bin').read_bytes()
        magic, size = struct.unpack_from('<4sI', src)
        self.assertEqual(magic, b'RE01')
        terms = list('鱼山小兔猫水日月鸟')
        offline = list(unpack(src[8:8+size]))
        studio = list(unpack(pack(terms)))
        self.assertEqual([t for t, _, _ in offline], terms)
        for (term, _, local), (_, _, remote) in zip(offline, studio):
            self.assertTrue(local == remote, f'Voice bank mismatch for {term}')

    def test_starter(self):
        terms = list('鱼山小兔猫水日月鸟')
        self.assertEqual(list(ITEMS)[:9], terms)
        cards = list(unpack(pack(terms)))
        self.assertEqual([card[0] for card in cards], terms)
        self.assertEqual([len(card[1][0]) for card in cards], [8,3,3,8,11,4,4,4,5])
        fish = cards[0][1][0]
        self.assertLess(fish[0][1], fish[-1][1])
        self.assertGreater(fish[0][0], fish[0][-2])
        self.assertLess(fish[-1][0], fish[-1][-2])
        self.assertEqual(len({card[2] for card in cards}), 9)

    def test_staged_bank_preserves_pronunciation_keys(self):
        bank = BytesIO()
        terms = ['鱼', '余', '雨', '音乐', '快乐']
        keys = ['yu2', 'yu3', 'yin1 yue4', 'kuai4 le4']
        samples = {key: bytes(range(200)) * (i+4) for i, key in enumerate(keys)}
        with ZipFile(bank, 'w') as archive:
            for key, sample in samples.items():
                archive.writestr(key, sample)
        cards = list(unpack(pack(terms, voice_bank=bank)))
        self.assertEqual([card[2] for card in cards], [samples[reading(t)] for t in terms])
        self.assertNotEqual(pack(terms), pack(terms, voice_bank=bank))
        with self.assertRaises(ValueError):
            pack(['鱼', '余', '猫'], voice_bank=bank)

    def test_mixed(self):
        requested = ['小兔', '兔', '小鱼', '小猫', '猫']
        cards = list(unpack(pack(requested)))
        self.assertEqual([card[0] for card in cards], requested)
        self.assertEqual(cards[0][1][1], cards[1][1][0])
        self.assertEqual(cards[3][1][1], cards[-1][1][0])

    def test_review_flag(self):
        terms = ['鱼','山','小兔']
        pure = bytearray(pack(terms))
        pure[8+15] = 1
        cursor = 8
        for _ in range(2):
            stroke, sound = struct.unpack_from('<II', pure, cursor + 16)
            cursor += 24 + stroke + sound
        pure[cursor + 15] = 1
        self.assertEqual(pack(terms, reviews={'鱼', '小兔'}), pure)

    def test_reject_malformed(self):
        for invalid in (None, [], ['鱼'] * 2, ['鱼'] * 13, ['鱼', '兔', '鱼'], ['鱼','鱼',''], ['鱼','鱼','a'],
                        ['鱼', '山', []], ['鱼', '山', '猫\0'], '鱼山小'):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                pack(invalid)

    def test_reading(self):
        self.assertEqual(reading('鱼'), 'yu2')
        self.assertEqual(reading('鱼'), reading('余'))
        self.assertNotEqual(reading('鱼'), reading('雨'))
        self.assertEqual(reading('小猫'), 'xiao3 mao1')
        self.assertEqual(reading('音乐'), 'yin1 yue4')
        self.assertEqual(reading('快乐'), 'kuai4 le4')
        self.assertEqual(reading('藏'), 'cang2')
        self.assertEqual(ITEMS['藏']['example'], '捉迷藏')
        self.assertEqual(reading('乐'), 'le4')
        self.assertEqual(reading('为'), 'wei4')
        self.assertEqual(reading('未入库'), '未入库')

    def test_complete(self):
        terms = list(ITEMS)
        singles = {term for term in terms if len(term) == 1}
        self.assertEqual(len(singles), 3000)
        self.assertGreaterEqual(sum(1 for term in terms if len(term) >= 2), 200)
        self.assertGreaterEqual(sum(1 for term in terms if len(term) >= 3), 30)
        seen = set()
        for term, metadata in ITEMS.items():
            self.assertRegex(term, '^[一-鿿]{1,4}$')
            self.assertEqual(set(metadata), {'stage','theme','example'})
            self.assertTrue(all(metadata.values()))
            self.assertIn(term, metadata['example'])
            if len(term) > 1:
                self.assertTrue(set(term) <= seen, term)
            self.assertEqual(len(reading(term).split()), len(term))
            for syllable in reading(term).split():
                self.assertRegex(syllable, '^[a-z]+[1-5]$')
            seen.add(term)
        for i in range(0, len(terms), 12):
            requested = terms[i:i+12]
            if len(requested) < 3:
                requested = terms[-3:]
            self.assertEqual([card[0] for card in unpack(pack(requested))], requested)

"""The path through 纸船送星星 must always play the matching local story line."""
from hashlib import sha256
import json
import re
from pathlib import Path
from struct import unpack_from
import unittest
from unittest.mock import patch
import zlib

ROOT = Path(__file__).resolve().parents[1]


class StoryAudio(unittest.TestCase):
    def test_questions_and_endings_match_device_order(self):
        from lab.story_lines import STORY_LINES
        keywords = (
            ('纸船', '灯塔', '小鸭'), ('灯塔', '刮风', '起雾'), ('小鸭', '刮风', '起雾'),
            ('风', '叶帆', '红鱼'), ('雾', '摇铃铛', '萤火虫'),
            *((item, '岸边', '上天') for item in ('叶帆', '红鱼', '铃铛', '萤火虫')),
            ('灯塔', '小船', '靠岸'), ('小窝', '小鸭', '回家'),
            ('天', '星光', '靠岸'), ('水里', '倒影', '回家'),
        )
        self.assertEqual(len(STORY_LINES), 13)
        for i, (line, words) in enumerate(STORY_LINES):
            with self.subTest(i=i):
                self.assertRegex(line, '.*'.join(keywords[i]))
                self.assertEqual(line.endswith('？'), i < 9)
                self.assertEqual(len(line), len(words.split()))
                for symbol, unit in zip(line, words.split()):
                    if symbol in '，。！？':
                        self.assertEqual(symbol, unit)
                    else:
                        self.assertRegex(unit, '^[a-z]+[1-5]$')

    def test_narration_matches_displayed_captions(self):
        from lab.story_lines import STORY_LINES
        source = (ROOT / 'components/app_hello/lab/story_view.c').read_text(encoding='utf-8')
        labels = re.findall(r'^    "([^"]+)",$', source, re.M)
        self.assertEqual(labels, [text for text, _ in STORY_LINES])
        self.assertLessEqual(max(map(len, labels)) * 22, 420)

    def test_checked_in_story_is_complete_and_within_budget(self):
        data = (ROOT/'media/story.bin').read_bytes()
        manifest = json.loads((ROOT/'tools/offline_voice.json').read_text())
        self.assertEqual(sha256(data).hexdigest(), manifest['sha256']['media/story.bin'])
        self.assertEqual(data[:4], b'ST01')
        self.assertLessEqual(len(data), 196000)
        pos = 4
        for i in range(13):
            count, = unpack_from('<H', data, pos)
            # Keep at least 2.5 s for each spoken choice and leave room under 4 s.
            self.assertTrue(10000 <= count <= 16000, i)
            end = pos+2+count
            self.assertEqual(zlib.crc32(data[pos:end]), unpack_from('<I', data, end)[0])
            self.assertGreater(len(set(data[pos+2:end])), 64, i)
            pos = end+4
        self.assertEqual(pos, len(data))

    def test_encoder_reuses_lab_format_with_low_nibble_first(self):
        import numpy as np
        import offline_voice as offline
        from lab.story_lines import STORY_LINES
        from library import pack
        model = object()
        # The two maximal signed steps encode as 7 then 15. Pad an odd final sample.
        samples = np.array([.5, -.5] * 2400 + [0.])
        with patch.object(offline, 'render', return_value=b'fixture') as synth, \
                patch.object(offline.lab, 'prepare', return_value=samples):
            data = offline.story_bank(model)
        self.assertEqual([call.args[:2] for call in synth.call_args_list],
                         [(model, words) for _, words in STORY_LINES])
        self.assertEqual(data[:7], b'ST01' + (2401).to_bytes(2, 'little') + b'\xf7')
        self.assertEqual(pack.check_story(data), data)
        for damaged in (b'LH01'+data[4:], data[:-1], data+b'0', data[:6]+b'\0'+data[7:]):
            with self.assertRaises(ValueError):
                pack.check_story(damaged)


if __name__ == '__main__':
    unittest.main()

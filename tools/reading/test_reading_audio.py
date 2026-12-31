"""Exercise the on-device and Studio formats without a service or credentials."""
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
from struct import unpack_from
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch
from zipfile import ZipFile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from reading import make_audio as audio
from studio import lessons, make_lessons, voice

# Test signal only, including long leading and trailing silences.
PCM = np.pad((np.sin(np.arange(6400) * .09) * 9000).astype('<i2'), 4800).tobytes()


class ReadingAudio(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.base = Path(folder.name)
        self.cache = self.base / 'cache'
        self.out = self.base / 'stage'
        synth = patch.object(voice, 'synthesize', return_value=PCM)
        self.speech = synth.start()
        self.addCleanup(synth.stop)

    def test_no_implicit_spending(self):
        with self.assertRaisesRegex(FileNotFoundError, '22'):
            audio.build(self.cache, self.out)
        self.assertFalse(self.out.exists())
        for args in (['--synthesize'], ['--max-new', '5'], ['--synthesize', '--max-new', '0'],
                     ['--synthesize', '--max-new', '-2'], ['--max-bytes', '0'],
                     ['--synth', '--max-new', '1'], ['--plan', '--max-new', '3'],
                     ['--plan', '--synthesize', '--max-new', '1']):
            with self.subTest(args=args), redirect_stderr(StringIO()), self.assertRaises(SystemExit):
                audio.main(['--cache', str(self.cache), *args])
        self.speech.assert_not_called()

    def test_plan_reads_no_credentials_and_writes_no_files(self):
        with patch.object(voice, 'request') as request, patch.object(voice, 'credential') as key:
            with patch.object(audio, 'LOCAL', self.base), redirect_stdout(StringIO()):
                audio.main(['--plan'])
                audio.main(['--plan', '--course'])
            key.assert_not_called()
            request.assert_not_called()
        self.speech.assert_not_called()
        self.assertEqual(list(self.base.iterdir()), [])

    def test_resume_and_starter_wire_format(self):
        with self.assertRaisesRegex(FileNotFoundError, '19'):
            audio.build(self.cache, self.out, synthesize=True, max_new=3)
        self.assertEqual([c.args[0] for c in self.speech.call_args_list], list('鱼山小'))
        self.assertFalse(self.out.exists())
        self.assertEqual(len(list(self.cache.glob('*.pcm'))), 3)
        audio.build(self.cache, self.out, synthesize=True, max_new=19)
        self.assertEqual([c.args[0] for c in self.speech.call_args_list],
                         [*'鱼山小兔猫水日月鸟', *audio.PHRASES])
        data = (self.out / 'reading.bin').read_bytes()
        magic, size = unpack_from('<4sI', data)
        self.assertEqual(magic, b'RE01')
        self.assertLessEqual(len(data), 240000)
        bank = self.out / 'voice.zip'
        self.assertEqual(data[8:8+size], lessons.pack(list('鱼山小兔猫水日月鸟'), voice_bank=bank))
        with ZipFile(bank) as new, ZipFile(lessons.ASSETS/'voice.zip') as old:
            self.assertEqual(set(new.namelist()), set(old.namelist()))
            self.assertNotEqual(new.read('yu2'), old.read('yu2'))
            self.assertEqual(new.read('yu3'), old.read('yu3'))
            sample = new.read('yu2')
            self.assertTrue(3200 < len(sample) < 4500)
        at = 8+size
        for _ in range(13):
            length, = unpack_from('<I', data, at)
            self.assertEqual(data[at+4:at+4+length], sample)
            at += 4+length
        self.assertEqual(at, len(data))
        manifest = (self.out/'review.tsv').read_text()
        self.assertIn('yu2', manifest)
        self.assertIn('余', manifest)
        audio.build(self.cache, self.out)
        self.assertEqual(self.speech.call_count, 22)
        with self.assertRaisesRegex(ValueError, 'budget'):
            audio.build(self.cache, self.out, max_bytes=65535)
        self.assertEqual((self.out/'reading.bin').read_bytes(), data)
        with patch.object(voice, 'SPEAKER', 'changed'):
            with self.assertRaisesRegex(FileNotFoundError, '22'):
                audio.build(self.cache, self.out)

    def test_course_is_by_whole_reading(self):
        jobs = audio.plan(course=True)
        self.assertEqual(len(jobs), 1685+13)
        self.assertEqual(jobs[:22], audio.plan())
        by_text = {job.text: job for job in jobs}
        self.assertNotIn('余', by_text)
        self.assertIn('行', by_text['形'].terms)
        self.assertIn('只', by_text['枝'].terms)
        self.assertIn('累', by_text['蕾'].terms)
        for job in jobs:
            if job.terms:
                self.assertIn(job.text, job.terms)
        self.assertEqual(by_text['鱼'].key, 'yu2')
        self.assertEqual(by_text['雨'].key, 'yu3')
        self.assertEqual(by_text['音乐'].key, 'yin1 yue4')
        self.assertEqual(by_text['快乐'].key, 'kuai4 le4')
        self.assertEqual(by_text['小鸟'].key, 'xiao2 niao3')
        report = StringIO()
        with redirect_stdout(report):
            audio.main(['--cache', str(self.cache), '--course', '--plan'])
        self.assertIn('1698', report.getvalue())
        self.speech.assert_not_called()
        self.assertFalse(self.cache.exists())

    def test_full_course_and_cache_only(self):
        self.cache.mkdir()
        for item in audio.plan(course=True):
            (self.cache/item.filename).write_bytes(PCM)
        audio.build(self.cache, self.out, course=True)
        self.speech.assert_not_called()
        with ZipFile(self.out/'voice.zip') as bank:
            self.assertEqual(len(bank.namelist()), 1685)
            for term in lessons.ITEMS:
                self.assertEqual(bank.read(lessons.reading(term)), bank.read('yu2'))

    def test_invalid_cache_fails_without_resynthesis(self):
        self.cache.mkdir()
        invalid = self.cache / audio.plan()[0].filename
        for raw in (b'', b'\0'*32000, PCM[1:], PCM*7, b'\x01\x00'*4800):
            invalid.write_bytes(raw)
            with self.subTest(length=len(raw)), self.assertRaises(ValueError):
                audio.build(self.cache, self.out, synthesize=True, max_new=2)
            self.speech.assert_not_called()
            self.assertFalse(self.out.exists())

    def test_joined_retry_must_fit_in_device_audio_buffer(self):
        self.cache.mkdir()
        for i, item in enumerate(audio.plan()):
            # Two long terms and the two corrective cues each fit individually.
            count = 63200 if i < 2 else 16000 if i in (11, 12) else 6400
            raw = (np.sin(np.arange(count) * .09) * 9000).astype('<i2').tobytes()
            (self.cache/item.filename).write_bytes(raw)
        with self.assertRaisesRegex(ValueError, 'retry'):
            audio.build(self.cache, self.out)
        self.assertFalse(self.out.exists())

    def test_bad_later_file_prevents_charges(self):
        self.cache.mkdir()
        (self.cache/audio.plan()[-1].filename).write_bytes(b'bad')
        with self.assertRaises(ValueError):
            audio.build(self.cache, self.out, synthesize=True, max_new=2)
        self.speech.assert_not_called()

    def test_legacy_clip_and_onset_checks(self):
        self.assertEqual(make_lessons.phonemes('zhong1'), ('zh', 'ong', '1', '_'))
        with self.assertRaises(ValueError):
            make_lessons.phonemes('zhong')
        with self.assertRaises(ValueError):
            make_lessons.mulaw(np.zeros(2000))
        with self.assertRaises(ValueError):
            make_lessons.trim(np.ones(8000))
        with self.assertRaises(ValueError):
            make_lessons.stroke([])
        session = Mock()
        session.run.return_value = [np.ones(4410)]
        clip = make_lessons.synth(['a'], (session, {'a': [3]}), 1.15)
        self.assertEqual(len(clip), 1600)
        # Pre-roll + pause + the actual word. No model or network required.
        samples = np.zeros(13700)
        samples[2200:3600] = .5
        samples[9000:12400] = np.sin(np.arange(3400) * .23)
        with patch.object(make_lessons, 'synth', return_value=samples):
            word = make_lessons.pronounce('yu2', None)
            self.assertTrue(3400 <= len(word) <= 4900)
            self.assertGreater(len(make_lessons.prompt('ni3 hao3 ，', None)), len(word))
        with patch.object(make_lessons, 'synth', return_value=np.zeros(12900)):
            with self.assertRaises(ValueError):
                make_lessons.prompt('ni3', None)
            with self.assertRaises(ValueError):
                make_lessons.pronounce('yu2', None)
        self.speech.assert_not_called()

    def test_historical_builder_stages_separately(self):
        real = self.base/'lesson_assets'
        real.mkdir()
        (real/'readings.tsv').write_text('鱼\tyu2\n余\tyu2\n', encoding='utf-8')
        (real/'voice.zip').write_bytes(b'preserve')
        source = self.base/'package'
        source.mkdir()
        for term in '鱼余':
            (source/f'{term}.json').write_text('{"medians":[[[1,1],[200,220]]]}')
        with patch.object(make_lessons, 'ROOT', real), patch.object(make_lessons, 'load_model') as load:
            make_lessons.build(self.base, self.out)
            load.assert_not_called()
            self.assertTrue((self.out/'medians.tsv').is_file())
            self.assertFalse((self.out/'voice.zip').exists())
            with patch.object(make_lessons, 'pronounce', return_value=b'legacy') as pronounce:
                make_lessons.build(self.base, self.out, legacy_piper=True)
                pronounce.assert_called_once_with('yu2', load.return_value)
        with ZipFile(self.out/'voice.zip') as bank:
            self.assertEqual(bank.read('yu2'), b'legacy')
        self.assertFalse((real/'medians.tsv').exists())
        self.assertEqual((real/'voice.zip').read_bytes(), b'preserve')

    def test_interrupted_run_retains_first_good_sample(self):
        self.speech.side_effect = [PCM, TimeoutError()]
        with self.assertRaises(TimeoutError):
            audio.build(self.cache, self.out, synthesize=True, max_new=22)
        self.assertEqual(len(list(self.cache.glob('*.pcm'))), 1)
        self.assertFalse(self.out.exists())


if __name__ == '__main__':
    unittest.main()

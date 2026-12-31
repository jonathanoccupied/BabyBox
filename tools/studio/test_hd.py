import json
import tempfile
import unittest
from unittest.mock import patch
import subprocess
from pathlib import Path
from catalog import Catalog
from intent import Intent
from test_catalog import short_video

class Media(unittest.TestCase):
    def setUp(self):
        t=tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.root=Path(t.name)
        self.db=Catalog(self.root/'db')
        self.wav=self.root/'water.wav'
        subprocess.run(['ffmpeg','-v','error','-f','lavfi','-i','anoisesrc=r=16000:d=0.8',str(self.wav)],check=True)

    def test_audio(self):
        choice=self.db.add(self.wav,'马桶冲水','冲水的声音',kind='voice',start=.1,end=.6)
        self.assertTrue(choice['source'])
        self.assertEqual(choice['seconds'],.5)
        self.assertEqual(self.db.source(choice['id'])[0].read_bytes(),self.wav.read_bytes())
        music=self.db.add(self.wav,'小溪','流水',kind='music')
        engine=Intent(self.db)
        self.assertEqual(engine.decide('我想听马桶冲水的声音'),(4,choice['id']))
        self.assertEqual(engine.decide('听小溪'),(3,music['id']))
        self.assertEqual(engine.decide('听音乐'),(3,music['id']))
        self.assertEqual(engine.decide('听留言'),(4,0))
        self.assertEqual(engine.decide('看视频'),(2,0))
        self.assertFalse(self.db.search('马桶冲水'))
        self.assertGreater(self.db.stream(choice['id']).stat().st_size,16000)

    def test_cut(self):
        clip=self.root/'a.mp4'
        short_video(clip)
        a=self.db.add(clip,'猫','小猫',start=.1,end=.3)
        self.assertEqual(a['seconds'],.2)
        self.assertAlmostEqual(a['duration'],.4,places=1)
        self.assertTrue(self.db.source(a['id'])[1].startswith('video/'))
        for start,end in [(-1,.2),(.3,.2),(0,999),(1,None),(False,True),(float('nan'),0)]:
            with self.assertRaises(ValueError):
                self.db.add(clip,'猫','',start=start,end=end)
        for kind in ['video','other']:
            with self.assertRaises(ValueError):
                self.db.add(self.wav,'水','',kind=kind)

    @patch.dict('os.environ', {'STUDIO_LAN_IP':'172.31.251.11','STUDIO_LEGACY_HOST':''})
    def test_legacy(self):
        from migrate import migrate
        (self.root/'kv').mkdir()
        (self.root/'media').mkdir()
        self.wav.rename(self.root/'media/water.wav')
        items=[dict(id='one',title='水声',kind='audio',published=False,deletedAt='yesterday',
                    audioUrl='http://172.31.251.11:8787/media/water.wav',trimStart=0,trimEnd=1,duration=1)]
        (self.root/'kv/assets.json').write_text(json.dumps(items))
        for _ in range(2):
            migrate(self.db,self.root)
        self.assertEqual(len(self.db.manage()),1)
        self.assertFalse(self.db.manage()[0]['enabled'])
        self.assertEqual(self.db.list(),[])

    @patch.dict('os.environ', {'STUDIO_LAN_IP':'172.31.251.11','STUDIO_LEGACY_HOST':'archive.invalid'})
    def test_reimport_preserves_privacy_and_offsets(self):
        from migrate import migrate, local
        (self.root/'kv').mkdir()
        (self.root/'media').mkdir()
        self.wav.rename(self.root/'media/water.wav')
        short_video(self.root/'media/train.mp4')
        prefix='http://archive.invalid:8787/media/'
        self.assertIsNone(local(self.root,prefix+'../kv/assets.json'))
        self.assertIsNone(local(self.root,'https://example.org/media/music.mp3'))
        sound=dict(id='water',title='水声',kind='audio',published=True,
                   audioUrl=prefix+'water.wav',trimStart=.2,trimEnd=.6,duration=.4)
        train=dict(id='train',title='火车',kind='video',published=True,
                   sourceUrl=prefix+'train.mp4',trimStart=.1,trimEnd=.3,duration=.2)
        preview=dict(id='preview',title='老片',kind='video',published=False,
                     previewUrl=prefix+'train.mp4',duration=.4)
        def snapshot():
            (self.root/'kv/assets.json').write_text(json.dumps([sound,train,preview,dict(kind='gallery')]))
            return migrate(self.db,self.root)
        first=snapshot()
        self.assertAlmostEqual(first[-1]['start'],.2)
        self.assertAlmostEqual(first[-2]['seconds'],.2)
        self.assertFalse(first[0]['enabled'])
        sound['published']=False
        again=snapshot()
        self.assertFalse(again[-1]['enabled'])
        self.assertEqual(len(self.db.manage()),3)

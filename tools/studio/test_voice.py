import base64
import unittest
from threading import Event
from time import monotonic
from unittest.mock import patch
import voice


@patch.dict(voice.os.environ, BABYBOX_ASR="doubao")
class VoiceTests(unittest.TestCase):
    def test_audio(self):
        self.assertEqual(voice.decode_stream([b'{"code":0,"data":null}',b'{"code":0,"data":"YWI="}', b'{"code":20000000}']),b'ab')
        for data in [[], [b'{"code":20000000}'],[b'{"code":1}'],[b'{"code":0,"data":null}',b'{"code":0,"data":"YWI="}']]:
            with self.assertRaises(ValueError):
                voice.decode_stream(data)

    def test_recognition(self):
        with patch.object(voice, 'request') as call:
            call.return_value.headers = {'X-Api-Status-Code':'20000000'}
            call.return_value.json.return_value = {'result':{'text':'看小火车'}}
            self.assertEqual(voice.recognize(bytes(32000)), '看小火车')
            content=call.call_args.args[2]
            self.assertEqual(base64.b64decode(content['audio']['data'])[:4],b'RIFF')
            for data in [b'',b'1',bytes(160002)]:
                with self.assertRaises(ValueError):
                    voice.recognize(data)

    @patch.object(voice, "credential", return_value="fixture")
    def test_partial_provider_transport(self, credential):
        pool = voice.PartialASR()
        with patch.object(voice.requests.Session,"post",autospec=True) as post:
            post.return_value.headers = {"X-Api-Status-Code":"20000000"}
            post.return_value.status_code = 200
            post.return_value.iter_content.return_value = ['{"result":{"text":"开始"}}'.encode()]
            self.assertEqual(pool.transcribe(b"ab", monotonic()+2.4), "开始")
            conn = post.call_args.args[0]
            self.assertEqual(pool.transcribe(b"ab", monotonic()+2.4), "开始")
            self.assertIs(post.call_args.args[0], conn)
            self.assertLessEqual(post.call_args.kwargs["timeout"].total, 2.4)
            self.assertFalse(post.call_args.kwargs["allow_redirects"])
            post.return_value.iter_content.return_value = [b"x"*65000]
            self.assertIsNone(pool.transcribe(b"ab", monotonic()+2.4))
            post.return_value.headers = {"X-Api-Status-Code":"20000003"}
            self.assertEqual(pool.transcribe(b"ab", monotonic()+2.4), "")
            post.return_value.status_code = 503
            self.assertIsNone(pool.transcribe(b"ab", monotonic()+2.4))
            post.return_value.status_code = 200
            post.return_value.headers = {"X-Api-Status-Code":"20000000"}
            post.return_value.iter_content.return_value = [b'{"result":{}}']
            self.assertEqual(pool.transcribe(b"ab", monotonic()+2.4), "")
            post.return_value.iter_content.return_value = [b'{"result":{"text":false}}']
            self.assertIsNone(pool.transcribe(b"ab", monotonic()+2.4))

    def test_partial_deadline(self):
        pool = voice.PartialASR()
        release = Event()
        start = monotonic()
        try:
            with patch.object(voice, "recognize", side_effect=lambda *args,**kw:release.wait(3)):
                self.assertIsNone(pool.transcribe(b"ab", start+.1))
                self.assertLess(monotonic()-start, .7)
        finally:
            release.set()

    @patch.object(voice, "SPEAKER", "fixture-speaker")
    def test_speaker(self):
        with patch.object(voice.requests, 'post') as post, patch.object(voice,'credential',return_value='fixture'):
            post.return_value.status_code=200
            post.return_value.iter_lines.return_value=[b'',b'{"code":0,"data":"YWI="}',b'{"code":20000000}']
            self.assertEqual(voice.synthesize("我在呢"),b'ab')
            fields = post.call_args.kwargs
            self.assertEqual(fields['json']['req_params']['speaker'],'fixture-speaker')
            self.assertEqual(fields['headers']['X-Api-Resource-Id'],'seed-icl-2.0')
            self.assertFalse(fields['allow_redirects'])
            post.return_value.status_code=403
            post.return_value.headers={'X-Api-Status-Code':'45000000'}
            with self.assertRaisesRegex(ValueError,'HTTP 403'):
                voice.synthesize("我在呢")
            post.return_value.status_code=200
            with self.assertRaisesRegex(ValueError,'ASR status'):
                voice.recognize(bytes(32000))

    def test_load_config(self):
        with patch.object(voice.Path, 'is_file',return_value=False), \
             patch.object(voice.Path, 'exists',return_value=True), \
             patch.object(voice.Path, 'read_text',return_value='UNRELATED=test\nDOUBAO_SPEECH_KEY="fixture"'), \
             patch.dict(voice.os.environ,{},clear=True):
            with self.assertRaises(ValueError):
                voice.credential()
            voice.os.environ['DOUBAO_SPEECH_KEY']='fixture'
            self.assertEqual(voice.credential(),'fixture')
            voice.os.environ['DOUBAO_SPEECH_KEY']='invalid value'
            with self.assertRaises(ValueError):
                voice.credential()

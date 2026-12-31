"""Check private voice packs with generated metadata and a two-tone ONNX test graph."""
import hashlib
from importlib.util import find_spec
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock,patch

from voice_lab import VoiceLab
import tts


def digest(data):
    return hashlib.sha256(data).hexdigest()


class LocalProfiles(unittest.TestCase):
    def setUp(self):
        tmp=TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.folder=self.root/"voices"
        self.folder.mkdir()
        self.addCleanup(patch.stopall)
        patch.dict(os.environ,{"BABYBOX_VOICE":"piper","BABYBOX_EXTRA_VOICES":"1",
                               "PATH":os.getenv("PATH","")},clear=True).start()
        self.metadata={"phoneme_type":"pinyin","num_speakers":2,"num_symbols":256,
                       "language":{"code":"zh_CN"},"audio":{"sample_rate":22050},
                       "phoneme_id_map":{s:[i] for i,s in enumerate("^ $ _ Ø 1 2 3 4 5 b a l iang zh i x iao y s ong h ui j ia 。".split())}}
        self.install(b"model")

    def install(self,model,**meta):
        config=json.dumps({**self.metadata,**meta}).encode()
        self.entry={"id":"demo","modelSha256":digest(model),"configSha256":digest(config),
                    "speakers":[{"id":0,"name":"测试甲"},{"id":1,"name":"测试乙"}]}
        (self.folder/"demo.onnx").write_bytes(model)
        (self.folder/"demo.onnx.json").write_bytes(config)
        self.manifest(self.entry)

    def manifest(self,*entries):
        doc={"version":1,"models":list(entries)}
        (self.folder/"manifest.json").write_text(json.dumps(doc))

    def lab(self):
        return VoiceLab(self.root,self.root,Mock(config=None))

    def test_opt_in_multiple_speakers_not_speed_variants(self):
        with patch.dict(os.environ,BABYBOX_EXTRA_VOICES="0"):
            self.assertEqual(len(self.lab().settings()["speakers"]),1)
        lab=self.lab()
        self.assertEqual([s["id"] for s in lab.settings()["speakers"]],["chaowen","demo-0","demo-1"])
        with patch("tts.synthesize",return_value=b"ab"*16000) as synth:
            lab.preview("bright","ducks","demo-1")
            self.assertEqual(synth.call_args.kwargs["speaker"].sid,1)
            self.assertEqual(lab.settings()["speaker"],"chaowen")
            self.assertTrue(lab.save("gentle","bright","chaowen","demo-0"))
            self.assertEqual(self.lab().settings()["speaker"],"demo-0")
            self.assertFalse(lab.save("bright","calm","chaowen","demo-1"))
            self.lab().synthesize("你好")
            self.assertEqual(synth.call_args.kwargs["speaker"].sid,0)
            with self.assertRaises(ValueError):
                lab.preview("bright","ducks","../private")
        (self.folder/"demo.onnx").write_bytes(b"changed")
        self.assertEqual(self.lab().check("voice")["state"],"error")

    def test_incompatible_or_untrusted_extra_packs_are_never_listed(self):
        for extra in ({"phoneme_type":"espeak"},{"language":{"code":"en_US"}},{"num_speakers":1},
                      {"audio":{"sample_rate":999}},{"phoneme_id_map":{"a":[1]}}):
            self.install(b"model",**extra)
            self.assertTrue(self.lab().settings()["packError"],extra)
        self.install(b"model")
        for entries in (({**self.entry,"id":"../bad"},), (self.entry,self.entry),
                        ({**self.entry,"configSha256":"0"*64},),({**self.entry,"speakers":[]},)):
            self.manifest(*entries)
            self.assertEqual(len(self.lab().settings()["speakers"]),1)
            self.assertTrue(self.lab().settings()["packError"])

    @unittest.skipUnless(all(find_spec(p) for p in ("numpy","onnx","onnxruntime","pypinyin")), "optional ONNX integration")
    def test_native_onnx_runtime_selects_speaker_and_rate(self):
        import numpy as np
        from onnx import helper as h,TensorProto,numpy_helper
        waveform=np.sin(np.arange(22050)*.04).astype("float32")*.1
        rows=numpy_helper.from_array(np.stack((waveform,-waveform)),name="waves")
        inputs=[h.make_tensor_value_info(k,TensorProto.INT64,shape) for k,shape in
                (("input",[1,None]),("input_lengths",[1]),("sid",[1]))]
        scales=h.make_tensor_value_info("scales",TensorProto.FLOAT,[3])
        output=h.make_tensor_value_info("output",TensorProto.FLOAT,[1,22050])
        graph=h.make_graph([h.make_node("Gather",["waves","sid"],["output"])],"fixture",
                            [*inputs,scales],[output],[rows])
        model=h.make_model(graph,ir_version=9,opset_imports=[h.make_opsetid("",17)])
        self.install(model.SerializeToString())
        lab=self.lab()
        a,b=(lab.preview("gentle","ducks","demo-"+str(sid)) for sid in (0,1))
        self.assertEqual(len(a),32044)
        self.assertNotEqual(a,b)

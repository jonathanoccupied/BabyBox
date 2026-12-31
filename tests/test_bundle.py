"""Exercise the offline release check without the SDK or a real flash image."""
from hashlib import sha256
import io
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1] / "tools"))
import check_bundle as bundle


class ReleaseChecks(unittest.TestCase):
    def archive(self, change=lambda m:m, extra=None):
        target = io.BytesIO()
        with zipfile.ZipFile(target, 'w') as out:
            parts = []
            for id_, (name, (kind, offset, limit)) in enumerate(bundle.LAYOUT.items(), 1):
                payload = bytes(4096) if id_ == 1 else b'X' * 256
                if kind == 'application':
                    payload = bytes(48)+b'test'.ljust(32,b'\0')+b'babybox'.ljust(32,b'\0')+bytes(144)
                out.writestr(name, payload)
                parts.append(dict(file=name, id=id_, kind=kind, target_offset=offset,
                                  size=len(payload), sha256=sha256(payload).hexdigest()))
            manifest = dict(schema='esp-iris-system-update/0.2',release='test', components=parts,
                            target=dict(chip_id=32, flash_size=16777216),
                            target_layout_sha256=parts[0]['sha256'], minimum_recovery_version='0.2.0')
            out.writestr("manifest.json", json.dumps(change(manifest)))
            if extra:
                out.writestr(extra,b'x')
        return target

    @patch('check_bundle.PARTITIONS',sha256(bytes(4096)).hexdigest())
    def test_partition_identity_capacity_and_application_label(self):
        with self.assertRaisesRegex(ValueError,"version mismatch"):
            bundle.validate(self.archive(lambda m: {**m,'release':'wrong'}),'wrong')
        with patch.dict(bundle.LAYOUT, {"ota_0.bin":("application",0x210000,128)}):
            with self.assertRaisesRegex(ValueError,"Invalid size"):
                bundle.validate(self.archive(),'test')
        with patch("check_bundle.PARTITIONS","x"*64):
            with self.assertRaisesRegex(ValueError,"partition layout"):
                bundle.validate(self.archive(lambda m:{**m,'target_layout_sha256':"x"*64}),'test')
        with self.assertRaisesRegex(ValueError,"too large"):
            bundle.validate(self.archive(lambda m:{**m,'padding':' ' * 17000}),'test')

    @patch('check_bundle.PARTITIONS',sha256(bytes(4096)).hexdigest())
    def test_valid(self):
        report = bundle.validate(self.archive(), 'test')
        self.assertEqual(report['ota_0.bin'], 0x470000-256)
        self.assertEqual(len(report),5)

    @patch('check_bundle.PARTITIONS',sha256(bytes(4096)).hexdigest())
    def test_no_personal_partition_or_version_mismatch(self):
        for archive in (self.archive(extra='messages.bin'),
                        self.archive(lambda m: {**m,'release':'other'}),
                        self.archive(lambda m: {**m,'components':m['components'][:-1]}),
                        self.archive(lambda m: {**m,'target':{}})):
            with self.assertRaises(ValueError):
                bundle.validate(archive,'test')

    @patch('check_bundle.PARTITIONS',sha256(bytes(4096)).hexdigest())
    def test_tampered_component(self):
        for field in ({'size':-1},{'id':2},{'target_offset':0xd00000},{'kind':'ota'},
                      {'sha256':'b'*64},{'file':'../library.bin'}):
            archive = self.archive(lambda m: {**m, 'components':[
                {**entry, **field} if entry['id']==5 else entry for entry in m['components']]})
            with self.assertRaises(ValueError):
                bundle.validate(archive,'test')


if __name__ == '__main__':
    unittest.main()

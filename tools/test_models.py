"""Offline model installer tests, including validation and partial failure."""
import contextlib
from dataclasses import replace
import io
from hashlib import sha256
import os
from pathlib import Path
import stat
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import models


class Installer(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.out = self.root/'private'
        self.cache = self.root/'cache'
        self.cache.mkdir()
        self.model = b'public offline data'
        self.spec = replace(models.PIPER, digest=sha256(self.model).hexdigest(), limit=100)
        self.config = replace(models.CONFIG, digest=sha256(b'{}').hexdigest())

    def prepare(self, **kwargs):
        with patch.object(models, 'PIPER', self.spec), patch.object(models, 'CONFIG', self.config):
            models.prepare(self.out, cache=self.cache, **kwargs)

    def test_cached_pair_reusable_without_internet_or_cache(self):
        (self.cache/'chaowen.onnx').write_bytes(self.model)
        (self.cache/'model.json').write_bytes(b'{}')
        with patch('models.download', side_effect=AssertionError):
            self.prepare(piper=True, offline=True)
            self.cache.rename(self.root/'moved')
            self.prepare(piper=True)
        self.assertEqual((self.out/'voice.onnx').read_bytes(), self.model)

    def test_reject_wrong_hash_or_missing_second_file_without_partial_install(self):
        (self.cache/'chaowen.onnx').write_bytes(self.model)
        for body in (None, b'bad'):
            if body:
                (self.cache/'model.json').write_bytes(body)
            with self.assertRaises(ValueError):
                self.prepare(piper=True, offline=True)
            self.assertFalse((self.out/'voice.onnx').exists())

    def test_unsupported_files_and_symlinks_do_not_trigger_replacement(self):
        self.out.mkdir()
        target = self.out/'voice.onnx'
        target.write_bytes(b'owner data')
        with self.assertRaises(ValueError):
            self.prepare(piper=True)
        self.assertEqual(target.read_bytes(), b'owner data')
        target.unlink()
        target.symlink_to(self.root/'not-there')
        with self.assertRaises(ValueError):
            self.prepare(piper=True)
        self.assertTrue(target.is_symlink())

    def test_download_is_pinned(self):
        def stream(spec, path):
            path.write_bytes(self.model if spec == self.spec else b'{}')
        with patch('models.download', side_effect=stream) as fetch:
            self.prepare(piper=True)
        self.assertEqual(fetch.call_count, 2)
        self.assertEqual((self.out/'voice.onnx.json').read_bytes(), b'{}')

    def test_corrupt_download_and_sized_limit(self):
        with patch('models.download', side_effect=lambda spec, path: path.write_bytes(b'bad')):
            with self.assertRaises(ValueError):
                self.prepare(piper=True)
        with self.assertRaises(ValueError):
            models.copy_limited(io.BytesIO(self.model), io.BytesIO(), 3)

    def test_extract_only_normal_files(self):
        for name in ('../escape', '/root', 'dir/../../test', 'x\\danger', 'C:/tmp', 'link'):
            with self.subTest(name=name):
                archive = self.root/'untrusted.zip'
                with zipfile.ZipFile(archive, 'w') as z:
                    info = zipfile.ZipInfo(models.VOSK_FOLDER+'/'+name)
                    if name == 'link':
                        info.external_attr = (stat.S_IFLNK | 0o777) << 16
                    z.writestr(info, b'bad')
                with self.assertRaises(ValueError):
                    models.unpack(archive, self.root/'folder')
        self.assertFalse((self.root/'escape').exists())

    def test_https_download_has_a_timeout_and_does_not_echo_redirects(self):
        with patch('models.build_opener') as http:
            http.return_value.open.return_value = io.BytesIO(self.model)
            target = self.root/'voice'
            models.download(self.spec, target)
            http.return_value.open.assert_called_once_with(self.spec.url, timeout=60)
            self.assertEqual(target.read_bytes(), self.model)
            http.return_value.open.side_effect = OSError('sensitive signed URL')
            with self.assertRaises(ValueError) as error:
                models.download(self.spec, self.root/'missing')
            self.assertNotIn('sensitive', str(error.exception))

    def test_fallback_on_storage_without_hard_links(self):
        (self.cache/'chaowen.onnx').write_bytes(self.model)
        (self.cache/'model.json').write_bytes(b'{}')
        with patch.object(models.os, 'link', side_effect=PermissionError()):
            self.prepare(piper=True, offline=True)
        self.assertEqual((self.out/'voice.onnx').read_bytes(), self.model)

    def test_existing_model_fingerprint(self):
        self.out.mkdir()
        folder = self.out/'vosk-model'
        folder.mkdir()
        (folder/'test').write_bytes(b'bad')
        with self.assertRaises(ValueError):
            self.prepare(asr=True)

    def test_invalid_redirect(self):
        with self.assertRaises(ValueError):
            models.HTTPSOnly().redirect_request(None, None, 302, '', {}, 'http://example.com/test')

    def test_cli_no_providers(self):
        with contextlib.redirect_stdout(io.StringIO()) as result:
            models.main(['--dir', str(self.out)])
        self.assertFalse(self.out.exists())
        self.assertIn('No',result.getvalue())

    @unittest.skipUnless(os.environ.get('BABYBOX_TEST_MODELS'), 'Local test cache not configured')
    def test_real_combined_offline_install(self):
        args = ['--dir', str(self.out), '--cache', os.environ['BABYBOX_TEST_MODELS'],
                '--asr', '--piper', '--offline']
        with patch('models.download', side_effect=AssertionError):
            models.main(args)
            models.main(args)
        self.assertTrue((self.out/'vosk-model/am/final.mdl').is_file())
        self.assertTrue((self.out/'voice.onnx.json').is_file())


if __name__ == '__main__':
    unittest.main()

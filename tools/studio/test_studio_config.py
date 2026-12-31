"""Deployment checks use synthetic host names and local files only."""
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import migrate
import server

LAN = '172.31.251.11'
LEGACY = 'archive.invalid'


@patch.dict(os.environ, {'STUDIO_LAN_IP': LAN, 'STUDIO_LEGACY_HOST': LEGACY})
class StudioNetwork(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.media = self.root / 'media'
        self.media.mkdir()
        self.clip = self.media / 'a file.mp4'
        self.clip.touch()

    def test_build_context_only_allows_public_runtime_files(self):
        # A negated directory rule can re-include its whole subtree. Grant
        # traversal only, then deny every child until explicitly listed.
        rules = Path(__file__).with_name("Dockerfile.dockerignore").read_text().splitlines()
        self.assertEqual(rules[0], "**")
        for i, rule in enumerate(rules):
            if rule.startswith("!") and rule.endswith("/"):
                self.assertEqual(rules[i+1], rule[1:] + "*")
        local_files = {s for s in rules if s.startswith("!build-local/") and not s.endswith("/")}
        self.assertEqual(local_files, {"!build-local/embeddings/vocab.txt",
                                       "!build-local/embeddings/bge-small-zh-v1.5.onnx"})
        self.assertIn("!tools/studio/studio_config.py", rules)

    def test_bind_and_expected_host_share_required_address(self):
        compose = Path(__file__).with_name('compose.yml').read_text()
        for port in (8844, 8845):
            self.assertRegex(compose, r'\$\{STUDIO_LAN_IP:\?[^}]+\}:' + str(port) + ':' + str(port))
        self.assertIn('STUDIO_LAN_IP: "${STUDIO_LAN_IP:?', compose)
        self.assertIn('STUDIO_LEGACY_HOST: "${STUDIO_LEGACY_HOST:-}"', compose)
        with patch('server.ssl.SSLContext'), patch('server.Catalog'), patch('server.create_app'), \
                patch('server.Thread'), patch('server.HTTP') as http:
            from unittest.mock import Mock
            toy, family = Mock(), Mock()
            http.side_effect = [toy, family]
            server.serve()
            self.assertEqual(toy.host, LAN + ':8844')
            self.assertEqual(family.host, LAN + ':8845')

    def test_local_loopback_only(self):
        with patch('server.ssl.SSLContext'), patch('server.Catalog') as catalog, \
                patch('server.Application') as app, patch('server.HTTP') as http:
            server.serve_local(self.root)
            catalog.assert_called_once_with(self.media)
            app.assert_called_once_with(self.root/'private', catalog.return_value, None)
            http.assert_called_once_with(('127.0.0.1', 8845), server.Handler)
            listener = http.return_value.__enter__.return_value
            self.assertFalse(listener.is_toy)
            self.assertTrue(listener.local_only)
            self.assertEqual(listener.host, "127.0.0.1:8845")
            listener.serve_forever.assert_called_once()
            catalog.return_value.audio.start.assert_called_once_with(speech=False)

    def test_local_media_link_refused(self):
        state = self.root / "local"
        state.mkdir()
        (state/"media").symlink_to(self.media)
        with patch('server.HTTP') as http, self.assertRaises(ValueError):
            server.serve_local(state)
        http.assert_not_called()

    def test_fail_closed_before_opening_any_socket(self):
        from studio_config import lan_ip
        for value in ('10.250.251.9', '192.168.251.12', LAN):
            os.environ['STUDIO_LAN_IP'] = value
            self.assertEqual(lan_ip(), value)
        for value in ('', '127.0.0.1', '0.0.0.0', '169.254.1.1', '::1', '192.0.2.1',
                      '100.64.0.1', '172.32.0.2', 'example.invalid', LAN+'\n', LAN+':8844'):
            with self.subTest(value=value), patch('server.HTTP') as http:
                os.environ['STUDIO_LAN_IP'] = value
                with self.assertRaisesRegex(ValueError, 'STUDIO_LAN_IP'):
                    server.serve()
                http.assert_not_called()
        os.environ.pop('STUDIO_LAN_IP')
        with self.assertRaisesRegex(ValueError, 'STUDIO_LAN_IP'):
            lan_ip()

    def test_explicit_legacy_hosts_and_media_only(self):
        with patch('socket.getaddrinfo', side_effect=AssertionError('No network lookups')):
            for host in (LAN, LEGACY, LEGACY.upper()):
                url = f'http://{host}:8787/media/a%20file.mp4'
                self.assertEqual(migrate.local(self.root, url), self.clip.resolve())
            outside = self.root / 'other.mp4'
            outside.touch()
            (self.media/'link.mp4').symlink_to(outside)
            for value in (
                    f'http://test.{LEGACY}:8787/media/a%20file.mp4',
                    f'http://{LEGACY}:8788/media/a%20file.mp4',
                    f'http://{LEGACY}:bad/media/a%20file.mp4',
                    f'http://someone@{LEGACY}:8787/media/a%20file.mp4',
                    f'file://{LEGACY}:8787/media/a%20file.mp4',
                    f'http://{LAN}:8787/media/%2e%2e/other.mp4',
                    f'http://{LEGACY}:8787/media/link.mp4',
                    f'http://{LEGACY}:8787/media/a%00file.mp4',
                    f'http://{LEGACY}:8787/notmedia/../media/a%20file.mp4',
                    f'http://{LEGACY}:8787/media/unknown.mp4', 'http://[bad:8787/media/a',
                    'http://192.0.2.9:8787/media/a%20file.mp4', None):
                with self.subTest(value=value):
                    self.assertIsNone(migrate.local(self.root, value))
        os.environ.pop('STUDIO_LEGACY_HOST')
        self.assertIsNone(migrate.local(self.root, f'http://{LEGACY}:8787/media/a%20file.mp4'))
        self.assertEqual(migrate.local(self.root, f'http://{LAN}:8787/media/a%20file.mp4'), self.clip.resolve())

    def test_reject_invalid_legacy_names(self):
        from studio_config import legacy_hosts
        for value in ('*', 'https://archive.invalid', 'archive.invalid:8787', 'archive.invalid/x',
                      '192.0.2.1', 'invalid..test', 'bad name', '-bad.example'):
            with self.subTest(host=value), self.assertRaisesRegex(ValueError, 'STUDIO_LEGACY_HOST'):
                os.environ['STUDIO_LEGACY_HOST'] = value
                legacy_hosts()


class StorageLimits(unittest.TestCase):
    def test_reserve(self):
        from studio_config import reserve_bytes
        self.assertEqual(reserve_bytes("2"),2*1024**3)
        self.assertEqual(reserve_bytes("30"),30*1024**3)
        for bad in ["0","-1","2.5","10000","bad",""]:
            with self.assertRaises(ValueError):
                reserve_bytes(bad)

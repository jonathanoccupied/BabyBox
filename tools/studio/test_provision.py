"""Provisioning tests use synthetic data and a TLS endpoint bound only to loopback."""
import contextlib
import hashlib
import http.client
import io
import json
from pathlib import Path
import socket
import ssl
import tempfile
from threading import Thread
import unittest
from unittest.mock import patch

import provision as p


class ProvisionTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.folder = self.root / "build-local"
        self.conf = self.root / "test.conf"
        self.conf.write_text("OTHER=ignored\nDOUBAO_SPEECH_KEY='fixture1'\nVOLCENGINE_API_KEY=fixture2\n")
        self.usb = self.root / "toy.json"
        self.token = "ab" * 32
        self.digest = hashlib.sha256(bytes.fromhex(self.token)).hexdigest()
        self.usb.write_text(json.dumps({"lines": ["toy pair_sha256=" + self.digest]}))
        self.ip = "10.10.10.123"

    def test_private_addresses_and_idempotence(self):
        for bad in ("127.0.0.1", "169.254.0.2", "0.0.0.0", "8.8.8.8", "::", "host",
                    "10.0.0.25\n", "192.0.2.1", "10.0.0.22:8123"):
            with self.assertRaises(ValueError):
                p.prepare(self.folder, bad)
        p.prepare(self.folder, self.ip)
        header = self.folder / "setup.h"
        cert = self.folder / "setup.crt"
        key = self.folder / "setup.key"
        self.assertEqual(key.stat().st_mode & 0o777, 0o600)
        content = header.read_text()
        self.assertIn('#define SETUP_HOST "10.10.10.123"', content)
        self.assertIn('#define SETUP_CERT ' + json.dumps(cert.read_text()), content)
        self.assertNotIn("PRIVATE KEY", content)
        pair = [file.read_bytes() for file in (header, cert, key)]
        p.prepare(self.folder, self.ip)
        with self.assertRaises(ValueError):
            p.prepare(self.folder, "192.168.10.1")
        self.assertEqual(pair, [file.read_bytes() for file in (header, cert, key)])
        key.chmod(0o644)
        with self.assertRaises(ValueError):
            p.prepare(self.folder, self.ip)
        key.unlink()
        with self.assertRaises(ValueError):
            p.prepare(self.folder, self.ip)
        self.assertFalse(key.exists())

    def test_configuration_and_log_validation(self):
        self.assertEqual(p.pair_digest(self.usb), bytes.fromhex(self.digest))
        self.usb.write_text(json.dumps(["pair_sha256=" + self.digest] * 2))
        self.assertEqual(p.pair_digest(self.usb), bytes.fromhex(self.digest))
        for data in ["", "pair_sha256=123", "pair_sha256=" + self.digest + "f",
                     "pair_sha256=" + self.digest + " pair_sha256=" + "a"*64]:
            self.usb.write_text(json.dumps(data))
            with self.assertRaises(ValueError):
                p.pair_digest(self.usb)
        with self.assertRaises(ValueError):
            p.pair_digest(self.conf)
        self.assertEqual(p.payload(self.conf), b'{"speech":"fixture1","ark":"fixture2"}')
        for bad in ("", "a b", "\x00", "🙊", "x"*128, "abc\nVOLCENGINE_API_KEY=123"):
            self.conf.write_text("DOUBAO_SPEECH_KEY=fixture1\nVOLCENGINE_API_KEY=" + bad)
            with self.assertRaises(ValueError):
                p.payload(self.conf)

    def local_server(self):
        p.prepare(self.folder, self.ip)
        bind = socket.socket.bind
        def loopback(sock, address):
            self.assertEqual(address, (self.ip, 8846))
            return bind(sock, ("127.0.0.1", 0))
        with patch.object(socket.socket, "bind", loopback):
            server = p.make_server(self.folder, self.usb, self.conf)
        self.addCleanup(server.server_close)
        return server

    def test_https_one_success_only_and_no_secrets_in_logs(self):
        server = self.local_server()
        context = ssl.create_default_context(cafile=str(self.folder / "setup.crt"))
        output = io.StringIO()
        def request(token, path="/setup", duplicate=False):
            conn = http.client.HTTPSConnection("xiaote.setup", server.server_port, timeout=2, context=context)
            conn._create_connection = lambda _, timeout, *args: socket.create_connection(server.server_address, timeout)
            try:
                conn.connect()
                cert = conn.sock.getpeercert()
                self.assertIn((("commonName", "xiaote.setup"),), cert["subject"])
                self.assertIn(("DNS", "xiaote.setup"), cert["subjectAltName"])
                conn.putrequest("GET", path)
                conn.putheader("X-Toy-Key", token)
                if duplicate:
                    conn.putheader("X-Toy-Key", token)
                conn.endheaders()
                response = conn.getresponse()
                body = response.read()
                self.assertEqual(len(body), int(response.getheader("Content-Length")))
                self.assertEqual(response.getheader("Cache-Control"), "no-store")
                return response.status, body
            finally:
                conn.close()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
            thread = Thread(target=p.run_once, args=(server, 5))
            thread.start()
            for token in ("", "00"*32, self.token.upper(), "fake-token"):
                self.assertEqual(request(token), (403, b""))
            self.assertEqual(request(self.token, "/setup?key=fixture1"), (404, b""))
            self.assertEqual(request(self.token, duplicate=True), (403, b""))
            self.assertEqual(request(self.token), (200, bytes(p.payload(self.conf))))
            thread.join(timeout=2)
            self.assertFalse(thread.is_alive())
            self.assertTrue(server.delivered)
            self.assertFalse(any(server.body))
            with self.assertRaises(OSError):
                request(self.token)
        self.assertEqual(output.getvalue(), "")

    def test_short_window_closes_without_request(self):
        server = self.local_server()
        p.run_once(server, 0.05)
        self.assertFalse(server.delivered)
        self.assertFalse(any(server.body))
        self.assertEqual(server.fileno(), -1)

    def test_cli_has_no_credential_options(self):
        captured = io.StringIO()
        with (patch.object(p, 'BUILD', self.folder), patch.object(p, 'CONF', self.conf),
              contextlib.redirect_stdout(captured), contextlib.redirect_stderr(captured)):
            self.assertEqual(p.main(["prepare", "--ip", self.ip]), 0)
            with patch.object(p, 'make_server') as server, patch.object(p, 'run_once') as once:
                server.return_value.delivered = True
                self.assertEqual(p.main(["serve", "--log", str(self.usb)]), 0)
                once.assert_called_once_with(server.return_value)
                server.return_value.delivered = False
                self.assertNotEqual(p.main(["serve", "--log", str(self.usb)]), 0)
            self.usb.write_text("{}")
            self.assertNotEqual(p.main(["serve", "--log", str(self.usb)]), 0)
        for private in (self.token, self.digest, "fixture1", "fixture2"):
            self.assertNotIn(private, captured.getvalue())


if __name__ == "__main__":
    unittest.main()

"""Account replacement and end-to-end HTTP authorization using synthetic users."""
from base64 import b64encode
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import test_server
import admins


def basic(pair):
    return "Basic " + b64encode(pair.encode()).decode()


class AdministratorTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        (self.root / "parent").write_text("old-fixture")
        self.path = self.root / "admins"
        self.data = admins.record("alice", "fixture-one") + admins.record("bob", "fixture-two")
        self.path.write_text(self.data)

    def test_only_new_accounts_and_no_secrets_in_file(self):
        self.assertNotIn("fixture", self.data)
        users = admins.Admins(self.root)
        for pair in ("alice:fixture-one", "bob:fixture-two"):
            self.assertTrue(users.accepts(basic(pair)))
            with patch("admins.hashlib.scrypt", side_effect=AssertionError("repeated KDF")):
                self.assertTrue(users.accepts(basic(pair)))
        for value in ("", "Bearer ab", "Basic !!!", "Basic /w==", basic("alice"),
                      basic("parent:old-fixture"), basic("bob:fixture-one"), "X" * 4096):
            self.assertFalse(users.accepts(value))

    def test_invalid_records_fail_closed(self):
        for data in ("", "broken", self.data * 2, self.data.replace("alice", "a/b"), "a:00:00"):
            self.path.write_text(data)
            with self.assertRaises(ValueError):
                admins.Admins(self.root)
        for name, password in (("!","fixture"),("a",""),("a","x\n")):
            with self.assertRaises(ValueError):
                admins.record(name, password)
        self.path.unlink()
        self.assertTrue(admins.Admins(self.root).accepts(basic("parent:old-fixture")))
        (self.root / "parent").write_text("")
        with self.assertRaises(ValueError):
            admins.Admins(self.root)


class AccessTest(unittest.TestCase):
    def test_admin_and_device_boundaries(self):
        case = test_server.Endpoints()
        self.addCleanup(case.doCleanups)
        case.setUp()
        (case.root / "admins").write_text(admins.record("alice", "test-one") +
                                         admins.record("bob", "test-two"))
        case.http.app = test_server.server.Application(case.root, case.catalog, None)
        case.call("GET", "/", case.parent, status=401)
        case.call("GET", "/", case.toy, status=401)
        for pair in ("alice:test-one", "bob:test-two"):
            header = {"Authorization": basic(pair)}
            case.call("GET", "/", header)
            case.call("GET", "/api/videos", header)
            case.call("GET", "/sync", header, status=403)
            case.call("GET", "/sync", {**header, "X-BabyBox-Studio": "1"}, status=404)
            case.call("PUT", "/api/videos?name=demo",
                      {**header, "X-BabyBox-Studio": "1", "Origin": "https://untrusted.invalid"},
                      b"", status=403)
        case.http.is_toy = True
        case.call("GET", "/sync", header, status=403)
        case.call("GET", "/sync", case.toy)

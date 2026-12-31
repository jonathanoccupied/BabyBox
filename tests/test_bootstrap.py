import io
import os
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import babybox as b

class Bootstrap(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "fresh"

    def run_cli(self,*args):
        output = io.StringIO()
        with redirect_stdout(output):
            b.launch(b.parse(["--state",str(self.root),*args]))
        return output.getvalue()

    def test_idempotent_and_secret_free(self):
        log = self.run_cli("--prepare-only")
        demo = self.root / "demo"
        password = (demo/"password.txt").read_text().strip()
        self.assertGreaterEqual(len(password), 20)
        self.assertNotIn(password,log)
        self.assertNotIn(password,(demo/"private/admins").read_text())
        self.assertIn("SHA256",log)
        self.run_cli("--prepare-only")
        self.assertEqual(password,(demo/"password.txt").read_text().strip())
        if os.name=="posix":
            self.assertEqual((demo/"private/server.key").stat().st_mode & 0o077,0)

    def test_addresses(self):
        for ip in ("0.0.0.0","8.8.8.8","127.0.0.1","169.254.1.1","::1","bad"):
            with self.assertRaises(ValueError):
                self.run_cli("--prepare-only","--lan",ip)

    def test_lan_and_pair(self):
        log = self.root.parent/"usb.json"
        log.write_text("pair_sha256="+"c"*64)
        header = self.root.parent/"build-local"/"studio.h"
        with patch.object(b,"HEADER",header):
            args = ["--prepare-only","--lan","192.168.0.8","--pair",str(log),"--firmware-header"]
            self.run_cli(*args)
            self.run_cli(*args)
            self.assertIn("STUDIO_AGENT 1",header.read_text())
            self.assertNotIn("PRIVATE KEY",header.read_text())
            log.write_text("pair_sha256="+"a"*64)
            with self.assertRaises(ValueError):
                self.run_cli(*args)
            with self.assertRaises(ValueError):
                self.run_cli("--lan","10.0.0.7","--prepare-only")

    def test_offline(self):
        self.run_cli("--prepare-only")
        with patch.object(b.subprocess,"run") as run:
            with patch.object(b,"compose") as compose:
                self.run_cli("--offline-voice","--preset","calm")
                env = compose.call_args.args[1]
                self.assertEqual(env["BABYBOX_VOICE"],"piper")
                self.assertEqual(env["BABYBOX_ASR"],"vosk")
                self.assertEqual(env["BABYBOX_AI_PROVIDER"],"off")
                self.assertEqual(env["BABYBOX_VOICE_PRESET"],"calm")
                self.assertIn("--asr",run.call_args.args[0])

    def test_guard_state(self):
        with self.assertRaises(ValueError):
            b.launch(b.parse(["--state",str(b.ROOT),"--prepare-only"]))

    def test_compose(self):
        with patch.object(b.subprocess,"run") as run:
            args = b.parse([])
            b.compose(args,dict(BABYBOX_UID="1000",BABYBOX_GID="100"))
            self.assertEqual(run.call_count,2)
            self.assertIn("--wait",run.call_args.args[0])
            b.compose(b.parse(["--stop"]),{})
            self.assertIn("stop",run.call_args.args[0])

    def test_demo_ip(self):
        from studio_config import lan_ip
        with patch.dict(os.environ,{"STUDIO_LAN_IP":"127.0.0.1","BABYBOX_DEMO":"1"}):
            self.assertEqual(lan_ip(),"127.0.0.1")
            with patch.dict(os.environ,{"STUDIO_LAN_IP":"0.0.0.0"}):
                with self.assertRaises(ValueError):
                    lan_ip()

    def test_demo_cannot_pair(self):
        with self.assertRaises(ValueError):
            self.run_cli("--pair","usb.json")
        with self.assertRaises(ValueError):
            self.run_cli("--firmware-header")

    def test_stop_has_no_side_effects(self):
        with patch.object(b,"compose") as compose:
            self.run_cli("--stop")
            self.assertTrue(compose.call_args.args[0].stop)
        self.assertFalse(self.root.exists())

if __name__=="__main__":
    unittest.main()

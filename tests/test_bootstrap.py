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

    @unittest.skipUnless(os.name == "posix", "Local demo requires macOS or Linux")
    @patch("shutil.which", new=lambda cmd: cmd)
    @patch("importlib.util.find_spec", return_value=True)
    def test_local_only_is_isolated(self, _):
        with patch.object(b, "compose") as compose, patch.object(os, "execve") as execute, \
                patch.dict(os.environ, {"STUDIO_LAN_IP":"0.0.0.0", "BABYBOX_AI_PROVIDER":"openai",
                                        "STUDIO_VOICE_TRANSCRIPTS":"1"}):
            log = self.run_cli("--local")
            compose.assert_not_called()
            local = self.root.resolve()/"local"
            password = (local/"password.txt").read_text().strip()
            self.assertIn("SHA256", log)
            self.assertNotIn(password, log)
            self.assertFalse((self.root/"demo").exists())
            executable, command, env = execute.call_args.args
            self.assertEqual(executable, sys.executable)
            self.assertEqual(command[-1], str(b.STUDIO/"server.py"))
            self.assertEqual(env["BABYBOX_LOCAL_DIR"], str(local))
            self.assertEqual(env["STUDIO_LAN_IP"], "127.0.0.1")
            self.assertEqual(env["BABYBOX_AI_PROVIDER"], "off")
            self.assertEqual(env["BABYBOX_ASR"], "off")
            self.assertEqual(env["STUDIO_VOICE_TRANSCRIPTS"], "0")

    @patch("os.execve")
    def test_local_rejects_mixed_modes(self, execute):
        for flags in (["--lan", "192.168.0.8"], ["--pair", "usb.json"], ["--firmware-header"],
                      ["--stop"], ["--offline-voice"], ["--cache", "."], ["--preset", "bright"]):
            with self.subTest(flags=flags), self.assertRaisesRegex(ValueError, "standalone demo"):
                self.run_cli("--local", *flags)
        execute.assert_not_called()
        self.assertFalse(self.root.exists())

    @unittest.skipUnless(os.name == "posix", "Local demo requires macOS or Linux")
    def test_local_never_falls_back_to_docker(self):
        with patch.object(b.shutil, "which", return_value=None), patch.object(b.subprocess, "run") as runner:
            with self.assertRaisesRegex(ValueError, "openssl"):
                self.run_cli("--local")
            runner.assert_not_called()

    @unittest.skipUnless(os.name == "posix", "Local demo requires macOS or Linux")
    @patch("shutil.which", new=lambda cmd: cmd)
    def test_local_explains_missing_dependencies(self):
        with patch("importlib.util.find_spec", return_value=None), patch.object(os, "execve") as execute:
            with self.assertRaisesRegex(ValueError, "requirements-local.txt"):
                self.run_cli("--local")
            execute.assert_not_called()
            self.assertFalse(self.root.exists())

    @unittest.skipUnless(os.name == "posix", "Local demo requires macOS or Linux")
    @patch("shutil.which", new=lambda cmd: cmd)
    @patch("importlib.util.find_spec", return_value=True)
    def test_local_prepare_and_reuse(self, _):
        with patch.object(os, "execve") as execute:
            self.run_cli("--local", "--prepare-only")
            execute.assert_not_called()
            password = self.root/"local/password.txt"
            first = password.read_text()
            self.run_cli("--local")
            self.assertEqual(password.read_text(), first)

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

    def test_voice_cli_overrides_explicit_environment_but_defaults_do_not_lock(self):
        with patch.object(b,"prepare"), patch.object(b,"compose") as compose, \
                patch.dict(os.environ, {}, clear=True):
            self.run_cli()
            self.assertEqual(compose.call_args.args[1]["BABYBOX_VOICE_PRESET"], "")
            os.environ.update(BABYBOX_VOICE_PRESET="bright", BABYBOX_ASR="vosk", BABYBOX_VOICE="espeak")
            self.run_cli()
            env = compose.call_args.args[1]
            self.assertEqual((env["BABYBOX_VOICE_PRESET"], env["BABYBOX_ASR"], env["STUDIO_TARGET"]),
                             ("bright","vosk","offline"))
            self.run_cli("--offline-voice", "--preset","calm")
            env = compose.call_args.args[1]
            self.assertEqual((env["BABYBOX_VOICE_PRESET"],env["BABYBOX_VOICE"]), ("calm","piper"))
            os.environ.update(BABYBOX_ASR="doubao", BABYBOX_VOICE="doubao")
            with self.assertRaises(ValueError):
                self.run_cli()
            self.run_cli("--asr","off","--voice","espeak")
            self.assertEqual(compose.call_args.args[1]["BABYBOX_ASR"], "off")
            with self.assertRaises(ValueError):
                self.run_cli("--offline-voice","--voice","espeak")
            os.environ["BABYBOX_VOICE_PRESET"]="broken"
            with self.assertRaises(ValueError):
                self.run_cli("--offline-voice")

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

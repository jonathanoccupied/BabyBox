"""Offline fixtures only. No host discovery, network, USB or GUI is required."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch
from concurrent.futures import Future

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import install_guide as guide

OP = "9987eaee-f091-45c1-a9a0-6609d53cf346"
USB = "usb:location=1-8:1.0"
TARGET = "test-a1b2c3d4"
PORT = dict(endpoint=USB, vid=0x303A, pid=0x4002, present=True,
            link_role="control", state="discovered", owner_session_id=None)


class Fixture:
    def __init__(self):
        self.calls = []
        self.gateways = []
        self.ports = [PORT]
        self.device = dict(guide.CONTRACT, endpoint=USB, device_id=TARGET, stale=False,
                           state="idle", firmware_mode="recovery", boot_id=34, app_version="0.4.1",
                           capability_names=["system_inventory", "system_update"],
                           queue={"running": [], "queued": []})
        self.inventory = {"partition_table_sha256": guide.LAYOUT}
        self.status = "succeeded"
        self.boot = 36
        self.fail_write = False

    def __call__(self, command, *args):
        self.calls.append((command, *args))
        if command == "status":
            return dict(gateways=self.gateways)
        if command == "list":
            return dict(ok=True, endpoints=self.ports, devices=[])
        if command == "device-status":
            return dict(ok=True, device=self.device, device_id=self.device["device_id"],
                        boot_id=self.device["boot_id"], inventory=self.inventory)
        if command == "system-update":
            if self.fail_write:
                raise TimeoutError
            self.device = dict(self.device, firmware_mode="normal", project_name="babybox",
                               app_version="2.0.0", firmware_sha256=guide.ELF, boot_id=self.boot)
            self.inventory = dict(self.inventory, last_operation_id=OP.replace("-", ""), last_result=0)
            return dict(ok=True, operation={"operation":{"operation_id": OP}})
        if command == "operation-status":
            return dict(ok=True, operation=dict(operation_id=OP, device_id=TARGET, status=self.status,
                        action="firmware.system_update", params={"archive_sha256":guide.SHA},
                        result=dict(healthy=True, validated=True, previous_boot_id=34, boot_id=self.boot)))
        raise AssertionError(command)


class GuideTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.sdk = Fixture()
        self.app = guide.Installer(self.root, self.sdk)
        self.data = b"local fixture"
        digest = patch.object(guide, "SHA", hashlib.sha256(self.data).hexdigest())
        digest.start()
        self.addCleanup(digest.stop)

    def test_verified_or_closed(self):
        self.assertEqual(guide.verify(self.data), self.data)
        for bad in (b"", b"changed"):
            with self.assertRaises(ValueError):
                guide.verify(bad)

    def test_block_incompatible_or_ambiguous(self):
        for bad in ([], [PORT,PORT], [dict(PORT,state="busy")], [dict(PORT,present=False)],
                    [dict(PORT,vid=1)], [dict(PORT,owner_session_id="foreign")],
                    [dict(PORT,endpoint="tcp:box")], [dict(PORT,link_role="data")]):
            self.sdk.ports = bad
            with self.assertRaises(ValueError):
                self.app.scan()
        self.assertNotIn("device-status", [c[0] for c in self.sdk.calls])
        self.sdk.ports = [PORT]
        original = self.sdk.device
        for bad in (dict(stale=True), dict(state="busy"), dict(firmware_mode="normal"),
                    dict(recovery_abi=1), dict(board_id="unknown"), dict(boot_id=None),
                    dict(chip_target="esp32s3"), dict(app_version="0.1.9"), dict(capability_names=[]),
                    dict(queue={"running":["op"],"queued":[]}), dict(device_id="--help")):
            self.sdk.device = dict(original, **bad)
            with self.assertRaises(ValueError, msg=str(bad)):
                self.app.scan()
        self.sdk.device = original
        self.sdk.inventory = {"partition_table_sha256":"f"*64}
        with self.assertRaises(ValueError):
            self.app.scan()

    def test_confirmation_requires_backup_and_unchanged_device(self):
        before = self.app.scan()
        for backup, confirm in [(False,TARGET),(True,""),(True,"wrong")]:
            with self.assertRaises(ValueError):
                self.app.install(before, self.data, backup, confirm)
        self.sdk.device = dict(self.sdk.device,boot_id=35)
        with self.assertRaises(ValueError):
            self.app.install(before, self.data, True, TARGET)
        self.assertNotIn("system-update", [c[0] for c in self.sdk.calls])

    def test_confirm_once_check_original_operation_and_live_evidence(self):
        before = self.app.scan()
        result = self.app.install(before, self.data, True, TARGET)
        self.assertIn("已核验", result)
        self.assertIn(("operation-status", OP), self.sdk.calls)
        sent = [c for c in self.sdk.calls if c[0] == "system-update"]
        self.assertEqual(len(sent), 1)
        self.assertEqual(sent[0][3:], ("--device-id", TARGET, "--endpoint", USB))
        self.assertFalse(self.app.pending.exists())

    def test_missing_reboot_and_unknown_outcome_never_retry(self):
        before = self.app.scan()
        self.sdk.boot = before.boot
        self.sdk.status = "outcome_unknown"
        with self.assertRaises(ValueError):
            self.app.install(before, self.data, True, TARGET)
        self.assertEqual(self.app.operation_id(), OP)
        self.sdk.status = "succeeded"
        with self.assertRaises(ValueError):
            self.app.recheck(OP)
        with self.assertRaises(ValueError):
            self.app.install(before, self.data, True, TARGET)
        self.assertEqual(sum(c[0] == "system-update" for c in self.sdk.calls), 1)

    def test_timeout_leaves_interlock_even_without_operation_id(self):
        self.sdk.fail_write = True
        with self.assertRaises(ValueError):
            self.app.install(self.app.scan(), self.data, True, TARGET)
        self.assertTrue(self.app.pending.exists())
        self.assertEqual(self.app.operation_id(), "")
        with self.assertRaises(ValueError):
            self.app.recheck("--help")
        with self.assertRaises(ValueError):
            self.app.install(self.app.scan(), self.data, True, TARGET)
        self.assertEqual(sum(c[0] == "system-update" for c in self.sdk.calls), 1)

    def test_file_download_and_sdk_validation(self):
        path = self.root/"firmware.irisfw"
        path.write_bytes(self.data)
        self.assertEqual(guide.package(path), self.data)
        with patch.object(guide.urllib.request, "build_opener") as opener:
            opener.return_value.open.return_value.__enter__.return_value.read.return_value = self.data
            self.assertEqual(guide.package(), self.data)
            opener.return_value.open.assert_called_once_with(guide.URL, timeout=60)
        with self.assertRaises(ValueError):
            guide.ReleaseRedirect().redirect_request(None, None, 302, "", {}, "http://example.invalid/")
        with patch.object(guide.workspace, "prepare"), patch.object(guide.workspace, "git", return_value="") as git:
            self.assertEqual(guide.prepare_sdk(self.root).sdk, (self.root/"sdk").resolve())
            git.return_value = "M mosaico.py"
            with self.assertRaises(ValueError):
                guide.prepare_sdk(self.root)

    def test_own_and_foreign_gateway(self):
        self.sdk.gateways = [dict(session=dict(project_path=str(self.root/"sdk/projects/babybox"), session_id="own"),
                                  reachable=True, closing=False)]
        self.sdk.ports = [dict(PORT,owner_session_id="own")]
        self.assertEqual(self.app.scan().identity, TARGET)
        self.sdk.gateways = [dict(session=dict(project_path="another"), claims=[{"owner":"another"}])]
        with self.assertRaises(ValueError):
            self.app.scan()

    def test_unknown_operation_identifier_cannot_be_replaced(self):
        self.sdk.status = "failed"
        with self.assertRaises(ValueError):
            self.app.install(self.app.scan(), self.data, True, TARGET)
        with self.assertRaises(ValueError):
            self.app.recheck("0099ffff-f091-45c1-a9a0-6609d53cf346")
        with self.assertRaisesRegex(ValueError, "failed"):
            self.app.recheck(OP)
        self.assertEqual(self.app.operation_id(), OP)

    def test_widget_actions_require_explicit_consent(self):
        try:
            import install_window as ui
        except ImportError:
            self.skipTest("Tk unavailable")
        # No display server required. Every callback uses the simulated SDK.
        def run(action):
            task = Future()
            task.set_result(action())
            return task
        worker = Mock()
        worker.submit.side_effect = run
        with (patch.object(ui, "ttk"), patch.object(ui, "tk"), patch.object(ui, "messagebox") as boxes,
              patch.object(guide, "prepare_sdk", return_value=self.sdk)):
            ui.ttk.Button.side_effect=lambda *args, **kwargs: Mock()
            window = ui.GuideWindow(Mock(), guide, worker, self.root)
            self.assertFalse(self.sdk.calls)
            path = self.root/"sim.irisfw"
            path.write_bytes(self.data)
            with patch.object(ui.filedialog, "askopenfilename", return_value=str(path)):
                window.choose_file()
            self.assertEqual(window.data,self.data)
            window.inspect()
            window.backed_up.get.return_value = False
            window.confirm()
            boxes.askyesno.assert_not_called()
            window.backed_up.get.return_value = True
            boxes.askyesno.return_value = False
            window.confirm()
            self.assertNotIn("system-update", [c[0] for c in self.sdk.calls])
            boxes.askyesno.return_value = True
            window.confirm()
            window.confirm()
            self.assertEqual(sum(c[0] == "system-update" for c in self.sdk.calls), 1)
            window.close()
            pending = self.root/"pending.json"
            pending.write_text(json.dumps({"operation_id":OP}))
            locked = ui.GuideWindow(Mock(), guide, worker, self.root)
            locked.number.insert.assert_called_with(0, OP)
            locked.submit.configure.assert_called_with(state="disabled")
            locked.query.configure.assert_called_with(state="normal")
            pending.write_text("broken")
            locked.refresh()
            self.assertIn("记录不完整",locked.info.set.call_args.args[0])
            locked.busy = True
            locked.close()
            locked.window.destroy.assert_not_called()
            self.assertEqual(sum(c[0]=="system-update" for c in self.sdk.calls),1)

    def test_command_argv_and_error_format(self):
        cli = guide.Iris(self.root)
        with patch.object(subprocess, "run") as run:
            run.return_value = subprocess.CompletedProcess([], 0, '{"gateways":[]}', "")
            self.assertEqual(cli("status","--all"), {"gateways":[]})
            self.assertEqual(run.call_args.args[0][-4:], ["iris","status","--all","--json"])
            payload = json.dumps({"ok":False, "details":{"operation_id":OP}})
            run.return_value = subprocess.CompletedProcess([], 5, "", payload)
            self.assertEqual(guide.operation_number(cli("system-update")), OP)
            run.return_value = subprocess.CompletedProcess([], 1, "", "private diagnostic")
            with self.assertRaisesRegex(ValueError, "SDK"):
                cli("list")


if __name__ == "__main__":
    unittest.main()

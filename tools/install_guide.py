"""Local, single-target BabyBox v2.0.0 USB installer. No USB access at startup."""
from __future__ import annotations

from dataclasses import asdict, dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory
import urllib.request

import workspace

VERSION = "2.0.0"
NAME = f"BabyBox-{VERSION}.irisfw"
URL = f"https://github.com/jonathanoccupied/BabyBox/releases/download/v{VERSION}/{NAME}"
MAX_BYTES = 12 * 1024 * 1024
SHA = "2530ec5fee7af6ca6212aaccc2f3883f47d3bea8786505e207f642e1e3631634"
# manifest.target_layout_sha256 and ota_0.bin esp_app_desc_t.app_elf_sha256.
LAYOUT = "e91338a4f632bd6d06eccb0744d7d8b163a89db134437b586c63390284f02278"
ELF = "9c6e304dafb13ca17f5217f5d5511b087a7e45d031bd400f7c4ef723ccf3ece9"
# Pinned esp-mosaico-utils/mosaico-tools/product_contract.json and
# firmware/recovery/partition-table.bin padded to its 4096-byte flash region.
FACTORY = "8d28cdded305dd5f31c4a2aec315e4577e8e55f8ade887775d543306e6eb59a6"
CONTRACT = dict(chip_target="esp32s31", product_contract="esp-mosaico/v2",
                board_id="esp-mosaico", layout_id="mosaico-retained-test-2m-v2", recovery_abi=2)
UNKNOWN = "写入结果未核实。请勿再次写入。保留 USB 和供电，查询原操作或检查 SDK 本地日志。"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify(data):
    require(0 < len(data) <= MAX_BYTES and hashlib.sha256(data).hexdigest() == SHA,
            "文件校验失败。请重新下载官方 BabyBox-2.0.0.irisfw。")
    return data


class ReleaseRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        from urllib.parse import urlsplit
        url = urlsplit(newurl)
        require(url.scheme == "https" and url.netloc in {
            "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com"},
            "下载地址发生变化，请从 GitHub 发布页手动下载后选择文件。")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def package(path=None):
    if path is not None:
        with Path(path).open("rb") as f:
            return verify(f.read(MAX_BYTES + 1))
    with urllib.request.build_opener(ReleaseRedirect()).open(URL, timeout=60) as f:
        return verify(f.read(MAX_BYTES + 1))


def object_or_empty(value):
    return value if isinstance(value, dict) else {}


def operation_number(payload):
    op = object_or_empty(payload.get("operation"))
    details = object_or_empty(payload.get("details"))
    result = object_or_empty(details.get("result"))
    for item in (op, object_or_empty(op.get("operation")), details, result,
                 object_or_empty(result.get("operation"))):
        identifier = item.get("operation_id")
        if valid_number(identifier):
            return identifier
    return ""


def valid_number(identifier):
    return isinstance(identifier, str) and re.fullmatch(
        r"[a-fA-F0-9]{8}(?:-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}", identifier)


class Iris:
    def __init__(self, sdk):
        self.sdk = sdk.resolve()

    def __call__(self, command, *args):
        require(command in {"list", "status", "device-status", "operation-status", "system-update"},
                "不支持的 SDK 操作。")
        result = subprocess.run(
            [sys.executable, str(self.sdk/"mosaico.py"), "iris", command, *args, "--json"],
            cwd=self.sdk/workspace.PROJECT, stdin=subprocess.DEVNULL, capture_output=True,
            encoding="utf-8", errors="replace", timeout=1200 if command == "system-update" else 240,
            env={**os.environ, "PYTHONUTF8":"1", "PYTHONIOENCODING":"utf-8"})
        try:
            payload = json.loads(result.stderr if result.returncode else result.stdout)
        except ValueError:
            payload = None
        require(isinstance(payload, dict), "SDK 返回格式异常，请检查 Git、网络与 Python 依赖。")
        if command != "system-update":
            require(result.returncode == 0 and (command == "status" or payload.get("ok") is True),
                    "SDK 未能读取状态。核对 USB、Vibe Mode 和当前项目，勿重复写入。")
        return payload


def prepare_sdk(root):
    sdk = root / "sdk"
    root.mkdir(parents=True, exist_ok=True, mode=0o700)
    workspace.prepare(sdk, None)
    for folder, _, _ in workspace.PINS:
        # A pinned HEAD alone is insufficient if a tracked tool was edited.
        require(not workspace.git(sdk/folder, "status", "--porcelain", "--untracked-files=no",
                                  "--ignore-submodules=all"), "本机 SDK 有修改，请勿继续。")
    return Iris(sdk)


def single_usb(ports, owners):
    require(isinstance(ports, list) and all(isinstance(p, dict) for p in ports),
            "无法核实 USB 列表。")
    connected = [p for p in ports if p.get("present") is True
                 and str(p.get("endpoint", "")).startswith("usb:") and p.get("vid") == 0x303A]
    control = [p for p in connected if p.get("link_role") != "data"]
    require(len(control) == 1 and len(connected) <= 2, "只连接一台 ESP-Mosaico，使用 USB 数据线并进入 Vibe Mode。")
    port = control[0]
    require(port.get("link_role") == "control" and port.get("pid") == 0x4002 and
            re.fullmatch(r"usb:[-A-Za-z0-9_./:=]+", port["endpoint"]),
            "未发现受支持的 Iris USB 控制端口。请检查 Vibe Mode，勿用 ROM 下载模式。")
    for item in connected:
        owner = item.get("owner_session_id")
        require(item.get("state") in {"discovered","idle"} and (owner is None or owner in owners),
                "设备正忙或归属其他项目。请先在原项目完成操作并释放设备。")
    return port["endpoint"]


@dataclass(frozen=True)
class Target:
    endpoint: str
    identity: str
    boot: int
    layout: str
    version: str


def target_from(payload, endpoint, installing):
    device = object_or_empty(payload.get("device"))
    inventory = object_or_empty(payload.get("inventory"))
    identifier, boot = device.get("device_id"), device.get("boot_id")
    require(device.get("stale") is False and device.get("endpoint") == endpoint and
            isinstance(identifier, str) and re.fullmatch(r"[a-zA-Z0-9][-a-zA-Z0-9_.:]{2,127}", identifier)
            and identifier == payload.get("device_id") and type(boot) is int
            and boot > 0 and boot == payload.get("boot_id"), "设备身份或启动编号不明确，请检查实时连接。")
    queue = object_or_empty(device.get("queue"))
    require(device.get("state") == "idle" and queue.get("running") == queue.get("queued") == [],
            "设备仍有操作，等待完成后再查。")
    require(all(type(device.get(k)) is type(v) and device[k] == v for k,v in CONTRACT.items()),
            "板型或分区协议不匹配。只支持 ESP-Mosaico ESP32-S31 和官方 v2 布局。")
    layout = inventory.get("partition_table_sha256")
    require(layout in (LAYOUT, FACTORY), "分区表不在已知范围，禁止写入。请按设备指南检查布局。")
    version = device.get("app_version")
    if installing:
        caps = device.get("capability_names")
        require(device.get("firmware_mode") == "recovery" and isinstance(caps, list) and
                "system_update" in caps and "system_inventory" in caps and
                isinstance(version, str) and re.fullmatch(r"0\.\d{1,3}\.\d{1,3}", version) and
                int(version.split(".")[1]) >= 2, "请先进入支持系统更新的 Vibe Mode（0.2.0 或更高的 0.x 正式版）。")
    else:
        require(layout == LAYOUT and device.get("firmware_mode") == "normal" and
                device.get("project_name") == "babybox" and version == VERSION and
                device.get("firmware_sha256") == ELF, UNKNOWN)
    return Target(endpoint, identifier, boot, layout, version)


class Installer:
    def __init__(self, root, iris):
        self.iris = iris
        self.root = root
        self.pending = root / "pending.json"

    def read(self, installing):
        gateways = self.iris("status", "--all").get("gateways")
        require(isinstance(gateways, list), "未能读取 SDK 归属记录。")
        owners = set()
        for gateway in gateways:
            session = object_or_empty(gateway.get("session"))
            if (isinstance(session.get("project_path"), str) and
                    Path(session["project_path"]).resolve() == (self.root/"sdk"/workspace.PROJECT).resolve()
                    and gateway.get("reachable") is True and gateway.get("closing") is False):
                owners.add(session.get("session_id"))
            else:
                require(gateway.get("claims") == [], "其他项目仍有设备归属，先在原项目核对。")
        listing = self.iris("list", "--details")
        endpoint = single_usb(listing.get("endpoints"), owners)
        payload = self.iris("device-status", "--endpoint", endpoint, "--inventory")
        return target_from(payload, endpoint, installing), payload["inventory"]

    def scan(self):
        return self.read(True)[0]

    def operation_id(self):
        if not self.pending.exists():
            return ""
        record = json.loads(self.pending.read_text(encoding="utf-8"))
        return operation_number({"operation":object_or_empty(record)})

    def install(self, target, data, backup, confirmed):
        require(not self.pending.exists(), UNKNOWN)
        require(backup is True and confirmed == target.identity, "请确认备份及设备编号。")
        require(self.scan() == target, "目标或启动状态已改变。请重新检查，未执行写入。")
        with TemporaryDirectory(dir=self.root) as stage:
            path = Path(stage)/NAME
            path.write_bytes(verify(data))
            verify(path.read_bytes())
            record = {"target": asdict(target), "archive_sha256": SHA}
            with self.pending.open("x", encoding="utf-8") as f:
                json.dump(record, f)
                f.flush()
                os.fsync(f.fileno())
            try:
                result = self.iris("system-update", "--bundle", str(path), "--device-id",
                                   target.identity, "--endpoint", target.endpoint)
                number = operation_number(result)
                require(number, UNKNOWN)
                receipt = Path(stage)/"receipt"
                receipt.write_text(json.dumps({**record, "operation_id": number}), encoding="utf-8")
                receipt.replace(self.pending)
                return self.recheck(number)
            except (OSError, subprocess.SubprocessError, ValueError) as error:
                raise ValueError(UNKNOWN) from error

    def recheck(self, number):
        require(valid_number(number), "请填写原操作 UUID。不要重新安装。")
        require(self.pending.exists(), "本机没有待核对的安装记录。请在原工作区查询。")
        record = json.loads(self.pending.read_text(encoding="utf-8"))
        require(record.get("operation_id", number) == number and record.get("archive_sha256") == SHA, UNKNOWN)
        before = Target(**record["target"])
        op = object_or_empty(self.iris("operation-status", number).get("operation"))
        require(op.get("operation_id") == number and op.get("device_id") == before.identity and
                op.get("action") == "firmware.system_update" and
                object_or_empty(op.get("params")).get("archive_sha256") == SHA, UNKNOWN)
        status = op.get("status")
        if status in ("queued", "running", "failed", "interrupted", "outcome_unknown", "cancelled"):
            raise ValueError(f"原操作状态 {status}。请勿再次写入。等待后查询原操作，必要时联系维护者。")
        result = object_or_empty(op.get("result"))
        require(op.get("status") == "succeeded" and result.get("validated") is True and
                result.get("healthy") is True and result.get("previous_boot_id") == before.boot, UNKNOWN)
        after, inventory = self.read(False)
        require(after.identity == before.identity and after.boot != before.boot and
                after.boot == result.get("boot_id") and inventory.get("last_result") == 0 and
                inventory.get("last_operation_id") == number.replace("-", "").lower(), UNKNOWN)
        self.pending.unlink()
        return "设备与新启动、2.0.0 固件和操作编号已核验。请在盒子上确认小熊首页、点书听读和实验。"


if __name__ == "__main__":
    try:
        from install_window import launch
        launch(sys.modules[__name__])
    except ImportError as error:
        sys.exit("需要 Python 3.10+ 和 Tk。请参阅 docs/DEVICE.zh-CN.md。" + str(error))

# 给 ESP-Mosaico 安装 BabyBox

[English](DEVICE.md) · **简体中文**

[首页](../README.zh-CN.md) · [功能与离线范围](FEATURES.zh-CN.md) · [安装 Studio](INSTALL.zh-CN.md)

**现在就想单机玩，选 USB 安装。** 通用固件内置 9 张入门字卡、135 关科学实验和录音回听。想同步家庭素材、使用完整课程，请直接看[私有固件构建与 USB 配对](BUILD.zh-CN.md)。通用包没有预设家庭服务器。

## 可选图形向导 · 仅限含此工具的源码版本

**实验功能，尚未通过真机或跨系统安装验收。** 向导只安装已发布的 **v2.0.0 单机版**，不包含开发中的新玩法。使用含 [install_guide.py](../tools/install_guide.py) 的 Git 克隆，需 Python 3.10+、Tk、Git、pip 和联网环境。SDK 路径不能有空格。若只有旧版压缩包或缺少 Tk，请看下方手动步骤。

在仓库根目录运行 `python3 tools/install_guide.py`，Windows 可用 `py tools/install_guide.py`。打开窗口不会访问设备。

1. 选「下载并校验官方固件」，或手动选择下方发布件。向导在内存中核对 SHA-256。保留旧安装包并自行备份原有资料，向导不会代为备份。
2. 只连接一台盒子，进入 Vibe Mode。点「准备固定版 SDK，检查单台 USB 设备」。首次会在用户目录的 `.babybox-install/sdk` 准备官方工具和依赖，启动项目网关并读取设备。只放行匹配的 ESP32-S31、官方 v2 合同与已知分区摘要，其他设备或占用状态一律停止。不要为绕过检查而擦机。
3. 看清设备编号和端口，勾选备份确认。点「核对设备并安装一次」，在最后对话框确认后才会重新检查并发起一次系统更新。保持供电和 USB。通过后仍须在盒子上确认小熊首页、朗读和实验。

**中断怎么办**　向导将操作编号、目标标识、启动编号及摘要留在本机 `.babybox-install/pending.json`。未核实前禁止再次写入。重开原窗口点「查询原操作」，只查询和比对，不会重写。编号缺失时在原 SDK 本地日志中查找。若仍不明确，请保留记录并按下方原操作指南排查，勿删除锁定记录或切换到手动安装。不要公开设备编号与日志。

## USB 安装 · 下载现成固件，无需编译

适用于 Vibe Mode 正常且使用 0.2 分区布局的 ESP-Mosaico ESP32-S31。先备份个人资料，保留原来的安装包。空白板或旧版分区请先按[官方说明初始化或迁移](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/device-modes_CN.md)。请勿整片擦除，也不要把压缩包当作裸镜像烧录。

**1. 下载并核验。** 把 [BabyBox-2.0.0.irisfw](https://github.com/jonathanoccupied/BabyBox/releases/download/v2.0.0/BabyBox-2.0.0.irisfw) 保存到系统的 `Downloads` 文件夹，保留[校验文件和许可包](https://github.com/jonathanoccupied/BabyBox/releases/tag/v2.0.0)。在 macOS 或 Linux 上准备 Git、Python 3.10+、`venv` 和 pip。首次安装需要联网。请在同一个 Bash 终端逐段执行，任何一步出错都先停下。

```bash
bundle="$HOME/Downloads/BabyBox-2.0.0.irisfw"
python3 - "$bundle" <<'PY'
import hashlib, pathlib, sys
digest = hashlib.sha256(pathlib.Path(sys.argv[1]).read_bytes()).hexdigest()
if digest != "2530ec5fee7af6ca6212aaccc2f3883f47d3bea8786505e207f642e1e3631634":
    sys.exit("SHA-256 mismatch")
print("SHA-256 OK")
PY
```

**2. 准备安装工具。** 确认出现 `SHA-256 OK` 后，在路径不含空格的空目录中运行以下命令。它会创建独立工作区，下载固定版本的 Mosaico 工具。无需编译 ESP-IDF。

```bash
git clone --depth 1 --branch v2.0.0 https://github.com/jonathanoccupied/BabyBox.git BabyBox
python3 BabyBox/tools/workspace.py babybox-sdk
cd babybox-sdk/projects/babybox
```

**3. 找到目标设备。** 用 USB 数据线只连接要安装的盒子，开机。首次扫描会按需下载 Python 依赖。若设备已被其他项目占用或正在更新，请先停止后续操作。

```bash
python3 ../../mosaico.py iris status --all --json
python3 ../../mosaico.py iris list --details
```

输入 `Endpoint:` 后的 USB 端点，不要带上后面的状态或归属信息。核对实时 `device_id`，私下记下当前 `boot_id`。

```bash
read -r -p "USB endpoint: " endpoint
test -n "$endpoint" && python3 ../../mosaico.py iris device-status --endpoint "$endpoint" --json
```

**4. 写入一次。** 确认目标后，输入刚查到的 Device ID。此步骤会写入设备，请保持供电和 USB 连接直至完成。工具根据当前目录选择项目。使用 `--bundle` 时不能加 `--project` 或 `--skip-build`。

```bash
read -r -p "Device ID: " device
test -n "$device" && python3 ../../mosaico.py iris system-update --bundle "$bundle" --device-id "$device" --endpoint "$endpoint" --json
```

**5. 检查安装结果。** 更新成功后执行下方命令，核对设备 ID 相同、启动 ID 已更新、应用状态正常。看到小熊首页后，点小书听发音，再点烧瓶试一个实验。

```bash
python3 ../../mosaico.py iris device-status --device-id "$device" --json
```

中途断开或出现 `outcome_unknown` 时，保存操作编号，将变量 `operation_id` 设为该编号，执行 `python3 ../../mosaico.py iris operation-status "$operation_id" --json`。先查 `operation.status`，按[官方说明](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/mosaico-cli_CN.md)核对原操作，结果明确前不要再次写入。请勿公开日志或设备标识。

## 创作社区安装 · 取得六位编号后使用

BabyBox 正在等待审核。上架后请从作品页取得六位 IDEA 编号，保留开头的零。

1. 按[官方图文指南](https://mosaico.ai/zh-hans/guide/install)，关机后长按右下角**电源键**进入 Vibe Mode。使用[本项目固定版本 SDK 的引导程序](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/device-modes_CN.md)时，按住 **AI 键**上电，出现 Vibe Mode 后松开。无需按 Boot 键。
2. 进入 **Settings → Wi-Fi** 连接网络，点 **Download**（部分版本显示 **Download Ideas**），或在首页左滑选 **Add IDEA**。
3. 输入六位编号，核对作品名称与兼容版本，确认下载。下载完成后再点**运行**。若系统询问，请选择 BabyBox 作为开机应用。下次短按电源键开机检查。

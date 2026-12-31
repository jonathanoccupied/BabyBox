# BabyBox · 固件构建与 USB 配对

[English](BUILD.md) · **简体中文**

[项目首页](../README.zh-CN.md) · [对话和识别](../tools/studio/PROVIDERS_CN.md) · [连接与缓存](../components/app_link/README.md) · [English quick reference](#english-quick-reference)

使用 ESP-Mosaico 的 ESP32-S31 开发板。只体验 Studio 时可以跳过本页。第 1–4 步都可以拔掉 USB 完成，到第 5 步才会操作设备。命令面向 macOS 或 Linux 的 Bash，使用同一个终端依次执行。建议使用独立且路径不含空格的开发目录。

| 要做的事 | 执行步骤 | 结果 |
| --- | --- | --- |
| 本地预览 | 1、2、4 的配置和模拟器 | 电脑运行交互版界面 |
| 制作通用离线包 | 1、2、4 | 不带家庭配置的升级包 |
| 连接自己的 Studio | 1–6 | 仅绑定自己工作台的设备 |

## 1 · 准备独立工作区

从 **Git 克隆** 的 BabyBox 根目录执行。需要 Git、Python 3.10+、CMake、原生 C/C++ 编译器、FFmpeg 和 ffprobe。首次下载需联网。准备工具只使用 Python 标准库。

```bash
python3 tools/workspace.py ../babybox-sdk
cd ../babybox-sdk
app=projects/babybox
git submodule status
```

[准备工具](../tools/workspace.py)按下表检出 SDK，再导出当前应用的 Git 提交到 `projects/babybox/`。这样 CMake 能找到工作区外层依赖。它不复制原仓库历史、工作树修改和未跟踪文件。GitHub 源码 ZIP 没有提交信息，请使用 Git 克隆。已有对应版本的本地 SDK 时，可将第一条命令换为 `python3 tools/workspace.py ../babybox-sdk --from-sdk /path/to/sdk`，准备工作区这一步可离线完成。

| 依赖 | 固定版本 |
| --- | --- |
| [ESP-Mosaico Vibe](https://github.com/esp-mosaico/esp-mosaico-vibe/tree/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45) | `1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45` |
| [BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/5f88b91e1be055d1d3674364123b2779a1758377) | `5f88b91e1be055d1d3674364123b2779a1758377` |
| [工具和 ESP-Iris](https://github.com/esp-mosaico/esp-mosaico-utils/tree/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1) | `f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1` |
| [ESP-IDF](https://github.com/espressif/esp-idf/tree/7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe) | `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe` |

重复执行会检查版本并保留本地工作区。它不会自动同步应用。修改原仓库后请先提交，再指定一个新目录，保留旧工作区以便回退。原仓库路径有空格时，可指定 `"$HOME/babybox-sdk"` 等独立目录，并对应调整 `cd`。后续命令都从生成的 SDK 根目录运行。

## 2 · 选择 ESP-IDF

已安装表中提交时，激活该版本后直接运行检查。全新安装可按[官方安装指南](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/linux-macos-setup.html)准备系统依赖，然后在新的目录安装指定版本。保留已有的其他 ESP-IDF 环境。

```bash
git init ../babybox-idf
git -C ../babybox-idf remote add origin https://github.com/espressif/esp-idf.git
git -C ../babybox-idf fetch --depth=1 origin 7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe
git -C ../babybox-idf checkout --detach FETCH_HEAD
git -C ../babybox-idf submodule update --init --recursive
../babybox-idf/install.sh esp32s31
. ../babybox-idf/export.sh
```

检查输出应与上表一致。遇到不匹配或 doctor 报错，先修复环境再继续。

```bash
git -C "$IDF_PATH" rev-parse HEAD
runner=submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py
python3 "$runner" --project "$app" doctor
```

## 3 · 可选，绑定家庭工作台

通用固件跳过本步，确保 `projects/babybox/build-local/` 不存在。该目录还可能包含旧版配置和家庭语音。发布固件请从全新工作区构建。

家庭使用时，让 Studio 主机保持固定的局域网 IPv4 地址。下面示例假设在同一台电脑编译和运行 Docker Compose 版 Studio。输入主机的实际内网地址，设备需能直接访问该地址。演示模式仅监听回环地址，无法给设备配对。

```bash
read -r -p "Studio LAN IPv4: " studio_ip
python3 "$app/babybox.py" --lan "$studio_ip" --firmware-header
```

首次启动会在主机私有目录生成本地证书和管理凭据。核对终端输出的证书指纹后再登录。写入应用的 `build-local/studio.h` 仅含地址、公开证书和 `STUDIO_AGENT=1`，设备只调用配对 Studio。模型密钥保留在服务端。切勿同时放置旧版 `setup.h`。只使用离线合成时无需云服务。若选择本地普通话识别与 Piper，在上面的命令和第 6 步的命令中都追加 `--offline-voice`，另按[对话指南](../tools/studio/PROVIDERS_CN.md)选择本地或云模型。

Studio 在另一台主机时，在该主机的 BabyBox 副本运行同一条启动命令，随后仅将生成的 `build-local/studio.h` 经可信通道复制到构建电脑的 `projects/babybox/build-local/studio.h`。不要复制私钥、口令或私有挂载目录。工作台地址或证书改变后，需要重新生成匹配的头文件并重建固件。

## 4 · 配置、预览、打包

在独立 Python 环境中安装 Iris 打包依赖，然后解析应用组件。首次解析会从组件仓库下载依赖。

```bash
python3 -m venv .tools/iris-bundle
iris_python="$PWD/.tools/iris-bundle/bin/python"
"$iris_python" -m pip install -r submodule/esp-mosaico-utils/ESP-Iris/components/esp_iris/tools/requirements.lock
idf.py -C "$app" -D IDF_TARGET=esp32s31 -D "ESP_IRIS_PYTHON=$iris_python" reconfigure
```

**检查本次开发版。** 模拟器首页应有两个圆形入口，小熊上方是红球，下方是纸船。点纸船，选「找小鸭 → 起浓雾 → 跟萤火虫 → 飞上天」，核对水里的倒影。可用小喇叭重听，点房子返回。请勿混用旧版界面、应用或素材。即使版本号相同，也要使用同一次构建的完整包。

预览使用原生 C 界面。第一条命令执行三秒冒烟检查，第二条提供交互预览。在终端给出的地址检查触摸、返回、换页和学习流程，再按 Ctrl+C 退出。麦克风、扬声器、面板刷新、Wi-Fi 和存储持久性仍需真机验证。

```bash
python3 mosaico.py project sim --project "$app" --headless --duration 3
python3 mosaico.py project sim --project "$app" --interactive
```

**可选，静音跑完纸船故事。** 在 SDK 根目录执行下面第一组命令。这个选项只影响本次模拟器的识字、实验和故事语音。它照常解码，在日志中写入采样数，不打开扬声器。停止模拟器后，正常启动不受影响。

```bash
mkdir -p "$app/build-tests"
BABYBOX_SIM_SILENT=1 python3 mosaico.py project sim --project "$app" --interactive 2>&1 | tee "$app/build-tests/story-sim.log"
```

在另一个终端从 SDK 根目录进入应用。使用装有 Playwright、Pillow 与 Chrome 的环境，把地址改为刚刚输出的本机地址。测试期间不要手动操作预览。脚本逐条核对 16 条路线、13 条字幕对应的语音长度、换结局、重听、返回和退出。完成后在原终端按 Ctrl+C。

```bash
cd projects/babybox
python3 tests/story_touch.py --url http://127.0.0.1:3222/ --sim-log build-tests/story-sim.log
```

构建应用和完整更新包。包内包含模型和本地媒体，生成后不会自动写入设备。

```bash
python3 "$runner" --project "$app" build
cmake --build "$app/build" --target system-update-bundle
bundle="$app/build/babybox-system-update.irisfw"
test -s "$bundle"
python3 "$app/tools/check_bundle.py" "$bundle" --version 2.1.0-dev
```

开发版把识字插图移入只读素材分区，请使用同一版本的完整更新包。不要单刷应用或混用旧素材。上面最后一条命令检查本地构建的分区目标、容量、摘要和应用版本，不能证明发布者身份。每次切换版本都使用全新的构建目录，避免复用旧的 sdkconfig。

不得公开带家庭头文件的产物、原始构建目录、日志或调试符号。检查待发布包中是否包含本机路径、私有地址、证书、凭据或私人素材。

## 5 · 通过 USB 更新

下面的更新会写入设备。仅适用于已运行 ESP-Mosaico 且身份可验证的设备。空白板或未验证设备应先阅读上游[设备模式](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/device-modes.md)和[首次安装指南](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/project-init.md)。备份用户数据，保留现有 Vibe Mode 和凭据。不要擦除整片闪存。

用数据线连接目标板。先确认没有其他项目占用设备或更新操作正在执行，再选择正确的设备。核对实时 Device ID、Boot ID 和模式。发现列表不能代替实时状态检查。归属冲突时先与原工作区协调，不要强行接管。

```bash
python3 mosaico.py iris status --all --json
python3 mosaico.py iris list --project "$app" --details --json
read -r -p "Device ID: " device
python3 mosaico.py iris claim --project "$app" --device-id "$device" --json
python3 mosaico.py iris device-status --project "$app" --device-id "$device" --json
```

确认目标和更新包都正确后执行一次完整系统更新。保持连接，等待 Vibe Mode 完成更新并回到应用。再次确认相同的设备身份、重启后的新 Boot ID 和正常应用状态。

```bash
python3 mosaico.py iris system-update --project "$app" --device-id "$device" --skip-build --json
python3 mosaico.py iris device-status --project "$app" --device-id "$device" --json
```

若中断或出现 `outcome_unknown`，保存操作编号，先运行 `python3 mosaico.py iris operation-status "$operation_id" --project "$app" --json` 核对原操作。需要继续验证时用同样的编号运行 `iris operation-reconcile`。在结果明确前不要重复写入。详见[上游操作说明](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/mosaico-cli_CN.md)。

## 6 · 配对与验收

仅在第 3 步启用 Studio 时执行。通过 Vibe Mode 配置 Wi-Fi，回到 BabyBox，在确认过身份的 USB 会话中提取配对指纹。日志按行输出 JSON，单独保存在私有临时目录。

```bash
umask 077
pair_dir="$(mktemp -d)"
python3 mosaico.py iris logs --project "$app" --device-id "$device" --snapshot --grep pair_sha256 --json > "$pair_dir/USB.json"
python3 "$app/babybox.py" --lan "$studio_ip" --pair "$pair_dir/USB.json"
```

如果 Studio 单独部署，仅将这份经过筛选的文件安全传给 Studio 主机，在其应用根目录运行 `python3 babybox.py --lan "$studio_ip" --pair USB.json`。两次启动要使用相同的主机、私有状态目录与语音参数。配对要求恰好一个不同的指纹。若为空，重新核对联网状态和当前启动日志。若出现多个设备的指纹，重新隔离目标并采集。不要公开日志或覆盖现有绑定。

在 Studio 查看配对状态，发布一份测试素材后验证设备同步、播放、暂停和返回。检查断网后仍能操作本地内容，重新上电后能读回一条测试留言。启用对话时，再分别检查识别、回答、朗读和中途取消。服务端显示「已配对」仅说明绑定记录存在。

## English quick reference

Use Git to clone BabyBox. Run section 1 from the application root, then stay in the generated SDK root. The helper exports committed files into `projects/babybox`, preserves existing work and never updates an existing copy in place. Use a new destination for a changed source tree. Select the exact ESP-IDF revision in section 2 and run the environment check.

For a generic offline build, skip section 3 and use a fresh workspace with no `build-local` directory. For home use, section 3 creates the private Studio state and a local firmware header. Copy only the public header if you build on another host. Keep all paired binaries and logs private. Section 4 runs the interactive simulator and produces a complete bundle without touching hardware.

Section 5 writes to a previously identified board. Check Gateway ownership, live device identity and boot state first. Wait for a new boot on the same board and verify the application. Investigate any unknown operation before retrying. In section 6, pair from a filtered USB log on the Studio host, preserving the same LAN address and options. Check playback, local operation and voice on the actual device.

# BabyBox Studio · 第一次开机

[English](INSTALL.md) · **简体中文**

[返回首页](../README.zh-CN.md) · [亲子玩法](LEARN.zh-CN.md) · [单机安装](DEVICE.zh-CN.md) · [配对版](BUILD.zh-CN.md) · [隐私](PRIVACY.zh-CN.md)

## 选择开始方式

| 手边有什么 | 从哪里开始 | 网络和设备 |
| --- | --- | --- |
| 只有 Mosaico | 先备份，再下载[通用固件与校验文件](https://github.com/jonathanoccupied/BabyBox/releases/latest)，或自行[构建固件](BUILD.zh-CN.md) | v2.0.0 内置 9 字，开发版有 9＋12 字。录音和实验离线可用 |
| Mac | 打开 Docker Desktop 或 OrbStack，运行 `./Start.command` | 仅这台电脑 |
| Windows | 打开 Docker Desktop 的 Linux 容器，双击 `Start.cmd` | 仅这台电脑 |
| Linux | `python3 babybox.py` | 仅这台电脑 |
| 家庭电脑、NAS 或小主机 | `python3 babybox.py --lan LAN_IP --offline-voice`，请将 `LAN_IP` 替换为主机的局域网 IPv4 地址 | 同一可信网络，需配对才能同步 |
| 电脑上没有 Docker | 见下方免 Docker 命令，使用 `python3 babybox.py --local` | 仅限本机，不可配对 |
| 只想在浏览器用 | [一键部署 Studio Lite](CLOUDFLARE.zh-CN.md) | 公开网页，记录和素材留在浏览器，不可配对 |

## 在 macOS 或 Linux 上免 Docker 运行

[下载 main 分支源码包](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)并完整解压。准备含 venv、pip 和 scrypt 的 Python 3.12，确认能在终端运行 `openssl`、`ffmpeg` 和 `ffprobe`。macOS 使用 Homebrew 可执行 `brew install python@3.12 ffmpeg openssl@3`。Ubuntu 24.04 可执行 `sudo apt install python3-venv ffmpeg openssl`。用普通用户在包含 `babybox.py` 的目录中运行下面几行。

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

首次安装需要下载依赖。下次只需激活同一环境并运行最后一行。按 Ctrl+C 退出。页面只监听 `127.0.0.1:8845`。按下面的登录步骤核对证书。默认密码文件为 `~/.babybox/local/password.txt`，素材保存在 `~/.babybox/local/media`。可浏览课程和编辑素材，只导入可信文件。本机演示不提供配对、同步、语音服务或对话。两种演示会占用相同端口，请先停止一种再启动另一种。

## 用 Docker Compose 运行

[下载 Studio 源码包](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)并完整解压，进入有 `babybox.py` 的目录。准备 Python 3.10 或更新版本（含 OpenSSL 和 scrypt）、Docker Engine、Compose v2.20+。执行 `docker compose version` 确认。首次构建会联网获取基础镜像和公开依赖。安装时如需模型，也会从公开源下载模型并核验校验值。没有安装 openssl 命令时，启动器尝试在 Docker 内生成证书。无需购买 API。

启动器会生成凭据，从源码构建镜像，并把地址、私有目录和存储卷传给 [Compose 服务](../tools/studio/compose.yml)。在解压后的源码目录中运行以下命令即可体验演示版。

```sh
python3 babybox.py
```

新版 Compose 默认保留 2 GiB 可用空间，上传前还需要至少两倍于上传体积的空闲空间。可用 `BABYBOX_RESERVE_GIB` 设置保留值，单位为 GiB，最小为 1。旧部署直接运行服务且未设置此值时继续保留 30 GiB。

## 三分钟熟悉 Studio

1. 启动完成后看到 BabyBox Studio 地址，再访问 [本机 Studio](https://127.0.0.1:8845/)。局域网模式请使用终端最后一行给出的地址。
2. 展开浏览器的证书详情，核对 SHA-256 和本机终端输出，忽略大小写与冒号。只有确认相符时才接受该站点的自签名证书。证书有效期两年。不会要求安装全局根证书。
3. 输入用户名 `parent`。密码在终端提示的 `password.txt` 文件中，请保管好。刷新浏览器不会清空 Basic 登录，公用电脑请使用隐私窗口并在用完后关闭所有隐私窗口。
4. 点「识字进度」浏览字表，然后到素材库添加一张手绘图片。未配对时不会出现真实的学习记录。

## 把 Studio 留在家里

为主机保留固定的私有 IPv4 地址。示例中的大写 IP 占位符要换成该地址。确保 Docker 有权绑定这个地址。不要做公网端口映射，关闭路由器对这两个端口的自动转发。设备通过 HTTPS 8844 连接，家长浏览器使用 HTTPS 8845。

```sh
python3 babybox.py --lan LAN_IP --offline-voice --preset gentle
```

音色可选 `gentle`（轻柔）、`bright`（明快）、`calm`（舒缓）。这是同一引擎的语速、音高或节奏预设。轻量版去掉 `--offline-voice`，使用 eSpeak NG 本地朗读并关闭语音识别。完整版用 Piper 和 Vosk。模型安装后推理可离线运行。对话模型另行选择，详见[本地 Ollama 与其他服务](../tools/studio/PROVIDERS_CN.md)。预先下载模型可用 `--cache 目录`，参见[声音指南](../tools/VOICES.zh-CN.md)。

**局域网配对需要一次私有构建。** 通用版没有你家的地址或证书。先按[构建说明](BUILD.zh-CN.md)准备设备项目，在该目录执行启动命令并加上 `--firmware-header`。若 NAS 和编译机分开，在 NAS 的源码目录执行后，只把 `build-local/studio.h` 复制到编译机的同名相对位置。编译、安装、连接设备，再取一次 USB JSON 日志。将日志留在私有目录。

```sh
python3 babybox.py --lan LAN_IP --offline-voice --pair /path/to/usb.json
```

只提取设备指纹。若已有其他设备或地址，启动器拒绝覆盖。更换设备前请单独备份和确认旧资料归属。配对后在 Studio 检查连接标志。若网络隔离，检查访客 Wi-Fi、NAS 防火墙和绑定地址。

## 日常管理

| 操作 | 命令或位置 |
| --- | --- |
| 停止本机体验 | `python3 babybox.py --stop` |
| 停止家庭版 | `python3 babybox.py --lan LAN_IP --stop` |
| 升级 | 先备份，更新源码后带原参数和相同的环境变量重新启动 |
| 仅生成配置 | 在启动命令后追加 `--prepare-only` |
| 默认目录 | 主目录的 `.babybox/demo` 或 `.babybox/lan`，可用 `--state` 指定仓库外位置 |
| 媒体卷 | Docker 的 `babybox_demo_media` 或 `babybox_lan_media` |
| 密钥 | 对应目录的 `private/`，按服务名称独立保存，禁止公开 |

同一 Docker 实例每种模式只运行一个实例。`--state` 只改变配置位置，不切换媒体卷。默认限制一个 CPU，可通过 `BABYBOX_CPUS` 调整，别超过 Docker 分到的核数。Linux 推荐普通用户运行，使用专用目录。NAS 须支持 Docker Compose 和目录映射。已有反向代理或旧版部署请先核对挂载、用户与端口，避免直接改名覆盖数据。

备份时先停服务，保存完整状态目录和媒体卷，二者都按敏感资料处理。恢复用同一地址、同一目录和同名数据卷。证书、IP 或设备变更需要重新做配对构建。停止和卸载容器不会删除数据，转让前请按[隐私指南](PRIVACY.zh-CN.md)处理。

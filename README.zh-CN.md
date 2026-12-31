[English](README.md) · **简体中文** · [繁體中文](README.zh-TW.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Español](README.es.md) · [Français](README.fr.md) · [Deutsch](README.de.md) · [Português (Brasil)](README.pt-BR.md)

![BabyBox · 一起识字，动手做实验](docs/assets/cover.png)

[装设备](docs/DEVICE.zh-CN.md) · [装管理端](docs/INSTALL.zh-CN.md) · [亲子玩法](docs/LEARN.zh-CN.md) · [声音](tools/VOICES.zh-CN.md) · [AI 与识别](tools/studio/PROVIDERS_CN.md) · [隐私](docs/PRIVACY.zh-CN.md) · [固件](docs/BUILD.zh-CN.md)

# BabyBox

**给 ESP-Mosaico 的亲子学习盒，能听音识字、动手做实验，也能收发家人的声音。** 找到「鱼」字，试试木头和石头谁会浮起来，再问小特「为什么铁船也能浮起来？」最后把自己的发现录给家人听。

### 孩子在 Mosaico 上怎么玩 · 2.1.0-dev

**点小熊下方的纸船，听《纸船送星星》。** 先让孩子选去灯塔还是找小鸭。遇到浓雾，摇铃还是跟着萤火虫？每一幕都会等孩子点图，不识字也能玩。点小喇叭重听，点房子回家。离线运行，无需账号、麦克风或工作台。

<img src="docs/assets/device-story-home.png" width="32%" alt="小熊下方的纸船是故事入口"> <img src="docs/assets/device-story.png" width="32%" alt="听故事，点灯塔或小鸭"> <img src="docs/assets/device-story-ending.png" width="32%" alt="小鸭跟着星星的倒影回家">

上图来自 Mosaico 原生模拟器。点小熊**上方的红球**还能玩五件亲子玩具，点**书**可轮换两包共 21 个入门字。烧瓶保留 135 关实验，进阶关有 41 组语音提示。[亲子玩法](docs/LEARN.zh-CN.md)

**先确认版本。** 这些新增内容需要本分支[配套的完整开发包](docs/BUILD.zh-CN.md)。下方 GitHub 下载与图形向导对应已发布的 **v2.0.0**。配对家里的工作台仍需单独编译。[验收范围](docs/QUALITY.zh-CN.md)

**家长预览**　没有盒子时可以用浏览器打开 `BabyBox-Lite.html` 试小球和接故事、整理识字卡。网页版和盒子分别运行，进度不互通。只有源码时，在根目录用 Node.js 24 和 Python 3.10+ 运行 `npm ci && npm run build:offline`，首次构建需联网。打开 `build-release/BabyBox-Lite.html`。重要标记请导出备份。

### 使用公开版

[下载通用固件与校验文件](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [下载 Studio 源码包](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip) · [在电脑上试用](#没有硬件也可以先试) · [查看全部功能和指令](docs/FEATURES.zh-CN.md)

- **只有盒子**　9 个入门字、全部 135 关实验、本机留言和固定语音口令，断网也能用。
- **配对家庭工作台**　添加自己的视频、歌曲和照片，双向收发语音，按进度学习 3,000 个汉字和 635 个词句。
- **再配置语音识别与大模型**　用普通话点播、问问题、接着追问，让小特记住或忘记小偏好。识别、对话和朗读都可以选本地方案。

设备和工作台界面使用简体中文，课程和语音使用普通话。顶部语言栏切换的是文档。基础功能不需要云账号或付费语音。

## 第一步 · 设备端怎么装

**想单机玩**，先备份盒子里的资料。装好就有 9 个入门字、135 关实验、录音回听和固定语音口令。

- **现在就装，用 USB。** 下载 [BabyBox-2.0.0.irisfw](https://github.com/jonathanoccupied/BabyBox/releases/download/v2.0.0/BabyBox-2.0.0.irisfw) 和[校验文件、许可包](https://github.com/jonathanoccupied/BabyBox/releases/tag/v2.0.0)。按 [USB 安装指南](docs/DEVICE.zh-CN.md)核验文件、连接数据线、确认设备，用 `iris system-update --bundle` 安装，无需编译。请勿整片擦写。重启看到小熊后，点小书听一听「鱼」。
- **社区审核通过后，可直接在盒子上装。** 从创意页取得六位编号。关机后长按电源键进入 Vibe Mode，在 **Settings → Wi-Fi** 联网。点 **Download**，输入编号，确认是 BabyBox，下载后点 **运行**。[不同版本的按键说明](docs/DEVICE.zh-CN.md)。
- **想同步家里的素材和学习记录**，可以跳过通用固件，直接看[接上家里的盒子](#接上家里的盒子)。通用固件没有预设家庭服务器。

## 第二步 · 管理端怎么装

| 使用场景 | 能做什么 | 安装方式 |
| --- | --- | --- |
| 家庭电脑或 NAS，长期使用 | 配对设备、转码、双向留言、识字进度和可选 AI | [Docker 局域网版](#接上家里的盒子) |
| 在电脑上先试试 | 浏览课程、导入素材、剪辑视频，无需设备 | [Docker 演示](#没有硬件也可以先试) 或 [免 Docker 本地启动](#免-docker-本地启动) |
| 没有服务器，想随手用 | Studio Lite 管理和打印识字卡、整理浏览器里的素材。不能配对、转码或接入 AI。 | [Cloudflare 一键部署](docs/CLOUDFLARE.zh-CN.md) |

[![一键部署 Studio Lite 到 Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

按钮会在自己的 Cloudflare 账号下创建公开网页。学习标记和文件保存在当前浏览器，清除网站数据会丢失。

### 没有硬件也可以先试

[下载最新版 Studio 源码包](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)并完整解压，在含 `babybox.py` 的目录打开终端。准备 Python 3.10+（推荐 3.12），启动带 Compose v2.20+ 的 Docker。运行下列命令，启动器会构建并启动容器。

```sh
python3 babybox.py
```

Windows 可双击 `Start.cmd` 或运行 `py babybox.py`，macOS 也可以运行 `./Start.command`。停止演示用 `python3 babybox.py --stop`。

### 免 Docker 本地启动

macOS 或 Linux 用户请下载 **main** 源码，准备 Python 3.12（含 venv）、OpenSSL 和 FFmpeg（含 ffprobe）。用普通用户在源码目录执行以下命令。这个版本只供本机体验，不启用语音服务。按 Ctrl+C 停止。

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

**两种演示方式如何登录？** 同时只启动一种。打开 [https://127.0.0.1:8845](https://127.0.0.1:8845)，核对证书指纹与终端输出一致。用户名 `parent`，密码在终端提示的文件里。打开 **识字进度 → 看图启蒙**，找到「鱼、山、小」。再到 **素材库 → 添加素材** 试着上传一幅画。两种演示各有独立的空素材库。

### 接上家里的盒子

在运行 Docker 的家庭电脑或 NAS 上，将 `LAN_IP` 替换为 **Studio 主机的内网 IPv4 地址**。编译配对固件需[用 Git 克隆项目](docs/BUILD.zh-CN.md)。首次启动会下载依赖和本地语音模型。

```sh
python3 babybox.py --lan LAN_IP --offline-voice --firmware-header
```

1. 打开终端给出的 HTTPS 地址，管理端口为 8845。核对证书后，用 `parent` 和家庭版密码登录。不要把 8844、8845 暴露在公网。
2. 按[私有固件构建与 USB 配对指南](docs/BUILD.zh-CN.md)把 `build-local/studio.h` 放进 SDK 工程，编译并安装自己的配对版，连上 Wi-Fi，再用筛选后的 USB 日志完成绑定。配对时保持主机和语音选项一致。
3. 上传一张测试图片，等设备同步后打开相册确认。上述命令开启 Vosk 和 Piper，对话模型需另配。[部署、备份和停止方式](docs/INSTALL.zh-CN.md)。

## 功能一览

### 设备端 · 孩子可以做什么

<img src="docs/assets/device.png" width="24%" alt="设备首页"> <img src="docs/assets/reading.png" width="24%" alt="听音找鱼"> <img src="docs/assets/ramp.png" width="24%" alt="斜坡挑战"> <img src="docs/assets/pond.png" width="24%" alt="沉沉浮浮">

| 功能 | 怎么玩 |
| --- | --- |
| AI 对话与语音控制 | 在首页点小熊「小特」。使用 `main` 源码构建的固件时，也可以用普通话说「小特小特」（Xiǎotè Xiǎotè）或「你好小特」（Nǐ hǎo Xiǎotè）。语音唤醒仅在首页生效。等小特回应后再提问。本机可试「听歌」等固定口令。配好语音助手后，试试「打开相册」「播放小火车的视频」「我想听儿歌」「把音量调到 30」，也能问答和追问。 |
| 偏好记忆 | 说「记住我最喜欢蓝色」。颜色、动物、食物、音乐和兴趣各可保存一项，支持查询、更新和忘记。同一台设备共用偏好。同一会话在 90 秒内最多沿用最近三轮。 |
| 视频播放 | 点电视，从四宫格选片，全屏播放。轻点中央暂停或继续，上下滑动切换视频。 |
| 音乐、故事和相册 | 点耳机听歌或故事，回首页、看照片也能接着听。列表左右滑换分类，照片点开后上下滑换一张。单机可试听小火车音效，家庭素材需自行添加。 |
| 录音和留言 | 进入录音页，点中央麦克风才开始，每条最长 20 秒。首页向左滑看留言波形、点卡片回听。语音指令只打开录音页。 |
| 看图识字 | 点小书，听音二选一，选错可重试，选对看笔顺动画。每轮三题。 |
| 科学实验 | 点烧瓶或从首页向右滑。小球、水、平衡、光影各 30 关，工程挑战 15 关。全部支持触摸，部分可以倾斜机身。进度保存在盒子上。 |
| 设备设置 | 按橙色 AI 键调音量、亮度和熄屏时间，或进入系统 Wi-Fi 设置。 |

**源码版省电设置**　按橙色 AI 键可以调整自动息屏时间，默认 1 分钟，轻触即可唤醒。电池供电时，息屏后继续闲置约 10 分钟会自动关机。播放音乐时可以息屏，音乐会继续播放。

### 管理端 · 家长可以做什么

- **整理家庭素材。** 批量拖入文件，自动转码。可预览、改标题和别名、按关键词搜索，检查照片方形裁切效果。视频可在时间轴选段另存，保留原片。
- **安排点播。** 单独启用或暂停素材，配对设备下次成功同步后更新。已缓存且可用的内容可离线播放，暂停不会删除原件。
- **双向留言。** 在浏览器录最长 60 秒的留言，先试听再发送。新版配对后需在「使用指南 → 盒子里的留言」同意备份已有和今后的录音。备份默认暂停点播，家长可先听再决定是否开放。
- **查看识字进度。** 看近七天的首次作答和提示情况，查单字、词句、学习阶段和下次复习时间。[查看示例报告](docs/assets/progress.png)。
- **检查服务。** 分别查看配对、语音识别、对话和朗读状态，服务和密钥在部署端配置。

[设备与工作台详细指南](docs/FEATURES.zh-CN.md) · [从一条鱼开始的亲子玩法](docs/LEARN.zh-CN.md)

![BabyBox Studio 素材库。家长可以预览和剪辑视频、播放音乐、查看图片或暂停一条语音](docs/assets/studio.png)

## 选择声音与对话方式

设备内置语音随资源包播放。Studio 的动态朗读默认用本地 **eSpeak NG**，提供柔和、明快、沉稳三种预设，也可换用 **Piper**。想和小特对话，可以分别配置 **Vosk** 语音识别和本地 **Ollama** 模型，也可以选择 DeepSeek、OpenAI、Qwen 或兼容接口。豆包识别和朗读可选。

在 **使用指南** 中检查配对状态、识别、对话和朗读分别由谁处理。云端可能收到语音或对话文本，并产生费用。请先查看[数据流与隐私](docs/PRIVACY.zh-CN.md)，再按[声音指南](tools/VOICES.zh-CN.md)和[服务配置](tools/studio/PROVIDERS_CN.md)选择。

## 一起改进 BabyBox

欢迎反馈读音、补充实验玩法或改进部署流程。提交问题时请附版本、复现步骤、预期结果和实际表现。请用自制示例复现，隐去儿童信息、设备标识、地址和凭据。课程资料来源与单独许可见[课程说明](tools/studio/LESSONS.zh-CN.md)。

[设备交互代码](components/app_hello/) · [Studio 源码](tools/studio/) · [固件构建与测试](docs/BUILD.zh-CN.md)

[参与贡献](CONTRIBUTING.md) · [版本记录](CHANGELOG.md) · [安全反馈](SECURITY.md) · [许可与来源](THIRD_PARTY.zh-CN.md)

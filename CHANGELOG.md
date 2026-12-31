# BabyBox changelog · 更新记录

## Unreleased · 尚未发布

### Family play · 2.1.0-dev

- Tap the paper boat on Mosaico to choose a five-scene story with four endings. All 13 Mandarin lines play offline. Replay, back and picture choices work without Studio.
- Run Studio Lite offline as one HTML file. Try two ball goals, a story relay, four profiles and conflict-aware practice backups.
- The device adds five toys, ten goals, 41 advanced hints and 12 more characters. Install matching application and library images together in a full bundle.
- Studio fixes ARM64 Vosk startup, adds speech checks and local voice previews and keeps message backups off until a paired parent opts in. Old firmware can still transmit. [Upgrade boundaries](docs/QUALITY.md).

- Mosaico 首页点纸船即可玩《纸船送星星》。五幕、四种结局，13 段普通话旁白可离线播放。可以重听、回退或换结局，无需工作台。
- 离线单文件试玩加入「别吵醒小熊」和《纸船送星星》。支持四种档案、跨标签冲突提示、标记导出、导入预览和撤销。
- 设备增加五件玩具、十个目标、41 组进阶提示和第二包 12 字。升级请用应用与素材匹配的完整包。
- 工作台修复 ARM64 识别服务启动问题，增加语音自检和本地试听。留言备份默认关闭，旧固件仍可能发送。[版本和验收范围](docs/QUALITY.zh-CN.md)

### Earlier changes on this branch · 其他更新

- New device builds default to a 1-minute screen timeout and keep saved preferences. On battery, 10 more idle minutes with the screen off trigger shutdown. Music, recordings and pending storage operations are protected.
- The repository home page is available in nine languages, with English as the default. The device and Studio interfaces remain in Simplified Chinese.
- Run a local Studio demo without Docker on macOS or Linux with `python3 babybox.py --local`. This demo runs on one computer without device pairing.
- Studio Lite for Cloudflare lets you browse the course and organize media. Practice marks and imported files stay in browser storage. Pairing and device sync require the full self-hosted Studio.

- 新版设备固件默认 1 分钟自动息屏，保留原有设置。电池供电时，息屏后再闲置约 10 分钟会自动关机。播放、录音和待保存的数据均有保护。
- 仓库首页提供九种语言，默认英文。设备和 Studio 界面仍为简体中文。
- 在 macOS 或 Linux 上运行 `python3 babybox.py --local` 可免 Docker 体验 Studio。本机演示不支持设备配对。
- 适用于 Cloudflare 的 Studio Lite 轻量版可浏览课程、整理素材。练习标记和导入的文件保存在本机浏览器中。设备配对和同步需使用自托管完整版 Studio。

## v2.0.0

The first standalone open-source release includes nine starter character cards, voice recording and playback, and five groups of experiments. Self-hosted Studio lets parents preview the full course, manage media and review practice records from a paired device.

- New installations default to local access. LAN deployments keep separate credentials and media.
- Course audio can be generated offline. BabyBox supports eSpeak NG, Piper and Vosk. Online recognition and synthesis require explicit opt-in.
- Leave chat off or select Ollama, OpenAI, Qwen, DeepSeek or a compatible service.
- Public firmware contains no home server details. Pairing with Studio requires a separate build. Back up your data before upgrading.

首个独立开源版本。设备提供九张入门字卡、录音回听与五组实验。自托管 Studio 可预览完整课程、管理媒体并查看配对设备的学习记录。

- 新装默认仅本机访问。局域网部署独立保存凭据与素材。
- 支持离线生成的课程语音、eSpeak NG、Piper 和 Vosk。在线识别与合成需要明确启用。
- 对话可关闭，或选择 Ollama、OpenAI、通义千问、DeepSeek 和兼容服务。
- 公开固件不携带家庭服务器信息，接入 Studio 需单独构建配对版。升级前请先备份。

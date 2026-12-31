# BabyBox · 小特实验室离线声音

[English](README.md) · **简体中文**

设备纸船入口使用 `media/story.bin`。`ST01` 头后依次存放 [13 段旁白](story_lines.py)，单段格式和下文进阶提示相同，整包上限 196,000 字节。某句播放失败时停止上一句，仍可看图选择。从仓库根目录运行 `python3 tools/test_story_audio.py` 核对字幕、顺序和资源包。在 macOS 上用 `sh tests/run_story.sh` 和 `sh tests/run_lab_audio.sh` 验证分支、画面和解码。

开发版另有 `media/hints.bin`。进阶 123 关每三关共用一条简短提示，点灯泡显示文字并听口令。缺失或本条校验失败时仍可读文字。`LH01` 头后依次存放 41 段独立 IMA ADPCM，沿用下方 `LA01` 的参数，每段末尾追加小端 CRC32，覆盖该段的长度字段和音频。预算 410,000 字节。用 `python3 tools/test_hints.py` 校验[文案和顺序](hints.py)。

`media/lab.bin` 包含 13 条普通话提示。实验室和开机欢迎语都使用[本地 Piper 普通话](../VOICES.zh-CN.md)生成。播放时无需联网或录音。语音已随固件发布，新设备安装时要带上 library 分区。第 7 条在语音前加上一声本地合成的铃声。

## 校验或重制

更新公开版请使用[一键离线生成器](../VOICES.zh-CN.md#一键离线重制设备素材)。它会重制五个主题共用的提示、识字包及开机声音。

在 `projects/babybox` 目录执行。测试语音脚本需要 NumPy、SciPy 和 requests。下列命令只使用模拟服务和仓库内的成品。试听文件经过与真机相同的 C 解码器。

```sh
python3 -m unittest discover tools/lab
sh tests/run_lab_audio.sh build-tests/lab-audio/cues.pcm
sh tests/run_lab_audio.sh --hints build-tests/lab-audio/hints.pcm
ffmpeg -f s16le -ar 16000 -ac 1 -i build-tests/lab-audio/hints.pcm build-tests/lab-audio/hints.wav
ffmpeg -f s16le -ar 16000 -ac 1 -i build-tests/lab-audio/cues.pcm build-tests/lab-audio/cues.wav
```

### 仅供私人版本的豆包工具

下列工具会覆盖本机的实验室音频文件。私人音色的产物不得进入公开版本。 保持 `CUES` 与 `components/app_hello/lab/audio.h` 中的顺序一致。已有录音缓存在被 Git 忽略的 `build-local/lab-speech/`，文件名由音色和文案决定。只用缓存重打包时运行 `python3 tools/lab/make_audio.py`。缺失文件会中止，不会自动发起网络请求。

使用豆包的按量计费服务前先确认调用范围。为当前进程提供 `DOUBAO_SPEECH_KEY` 和有权使用的 `BABYBOX_DOUBAO_SPEAKER`，再运行 `python3 tools/lab/make_audio.py --synthesize`。只会合成缓存缺失的固定提示。失败后可以续跑，全部通过时才替换成品。不要提交密钥、设备配置或原始语音缓存。

脚本将 16 kHz 单声道 PCM 低通降采样到 8 kHz，保留首尾发音余量和句内停顿，统一响度并限制峰值。逐句听审并运行上述测试，确认读音、音量和铃声，再重建系统更新包。

## 本机专属称呼

仅在本机的 `build-local/lab-lines.txt` 放三行短句，依次为开场、铃铛响、跷跷板平衡。每行最多 24 个字。使用 `python3 tools/lab/make_audio.py --personal` 从本地缓存生成 `build-local/lab-extra.bin`。只有获得对应文案的计费授权后才可附加 `--synthesize`。缺少文件或缓存时默认停止。只用缓存时无需联网。使用 `--synthesize` 会把待合成的称呼和文案发送到云端并产生费用。不要使用儿童真实姓名或其他个人信息。不要公开文字、录音或私人固件。

设备构建检测到这份扩展时，在 library 中生成 `LA02`，追加三条与通用提示同格式的独立音频。开场和成功鼓励各自轮换，连续点喇叭重复刚听到的声音。移走扩展后重新打包即恢复公共版。模拟器默认只播放通用提示。不要把本机生成的 library 或系统更新包发布为公共版。

## 数据格式

文件头为 `LA01`，随后是 13 段独立的单声道 8 kHz IMA ADPCM。每段以小端 16 位无符号数记录后续字节数，每字节先读低四位再读高四位。每段起始预测值和步长索引均为零。解码器仅解压本次提示，将样本转换成 G.711 μ-law，通过识字的声音接口交给播放队列。

公共语音预算为 99,000 字节，单条最长 4 秒。扩展内容时保持枚举和资源顺序一致，重新核对应用与媒体分区余量。

## 首页入口与模拟器

用 librsvg 的 `rsvg-convert tools/lab/flask.svg -o components/app_hello/ui/art/lab.png` 重建首页图标。其余画面由原生 C 绘制。启动方式见[项目说明](../../docs/BUILD.zh-CN.md)。在首页运行 `python3 tests/lab_touch.py --url http://127.0.0.1:3222/`，端口以实际输出为准。脚本从浏览器向原生模拟器发送触摸事件，检查五个主题、跨主题探险、选关、拖动、重试、返回和首页右滑。截图保存在 `build-tests/lab-frames/`。

每组从尚未完成的第一关继续，黄色按钮重试，绿色按钮换关。点顶部标题选关。进阶玩法点灯泡查看提示，成功时只播放通用铃声的前 440 毫秒。要在模拟器中测试硬件输入，启动前将 `BABYBOX_SIM_INPUT` 设为不存在的本地测试文件绝对路径，并给 `tests/lab_touch.py` 传入同一路径作为 `--control`。文件中第一列为 AI 按键序号，每改变一次触发一次按键。第二列为 -100 到 100 的左右倾斜量。还可在同一行追加前后倾斜、转动、相对航向和轻动序号，三个轴值都在 -100 到 100 之间，序号变化时只触发一帧。模拟器不会重启设备或更改网络。

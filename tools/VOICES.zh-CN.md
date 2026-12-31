# BabyBox · 声音与离线语音

[English](VOICES.md) · **简体中文**

**直接使用**　设备已经带有普通话欢迎语、留言示范、识字首包与实验室提示。工作台带有配套字词库。播放这些声音无需模型、云账号、麦克风或 API 密钥。

**自选声音**　工作台将动态回复转换成声音。默认用本地 eSpeak NG。更换这一项不会改动已装入设备的固定提示。语音识别、对话模型与朗读各自配置。仅将朗读设为本地并不能保证整个对话都在本地处理。

| BABYBOX_VOICE | 运行条件 | 声音与数据 |
| --- | --- | --- |
| `espeak`，默认 | 在工作台的 PATH 中安装 `espeak-ng` 与 FFmpeg | 本机普通话，无需模型文件。适合轻量部署，声音较机械 |
| `piper` | 见下文的本地普通话模型和 Python 依赖 | 本机神经网络合成。首次请求加载模型，后续复用，不会自动下载语音包 |
| `doubao` | 自备凭据与获授权的音色，按服务条款配置 | 明确选择此项后将待朗读文字发给云服务，可能产生费用 |

`BABYBOX_VOICE_PRESET` 可选 `gentle`（默认，柔和）、`bright`（明快）或 `calm`（沉稳）。eSpeak NG 使用不同语音变体、音高和速度。Piper 超文为单说话人，三种设置调节语速。豆包按自身账号的音色设置工作。

## 先试听，再选择

在 Docker 版工作台打开 **使用指南 → 试听小特的回答**。没有盒子也可以试听。选择预设和一句测试内容，点 **试听**。默认句是“把两只小鸭送回家”，还可以试数字、轻声和多音字。硬件自带提示、识字录音和家人留言不变。Python 的 `--local` 演示及 Studio Lite 不提供语音服务。

| 想试什么 | 在项目根目录执行 | 结果 |
| --- | --- | --- |
| 轻量朗读 | `python3 babybox.py` | 默认 eSpeak NG，识别和聊天默认关闭 |
| 只装神经网络朗读 | `python3 babybox.py --voice piper` | 下载或校验超文的模型及参数 |
| 只装识别，保持轻量朗读 | `python3 babybox.py --asr vosk --voice espeak` | 可用内置样本检查普通话识别 |
| 同时安装两者 | `python3 babybox.py --offline-voice` | 启用 Vosk 和 Piper。对话模型仍需[单独设置](studio/PROVIDERS_CN.md) |

这些示例假定未提前设置服务变量。家庭部署需保留原来的 `--lan` 和地址，用同一启动命令重建。不要把 `--offline-voice` 与 `--asr` 或 `--voice` 混用。单独选择时，命令行选项优先于 `BABYBOX_ASR` 和 `BABYBOX_VOICE`。本地模式不会因失败转用收费服务。

**保存和锁定。** 点击 **使用此预设** 会先合成校验，再保存到当前工作台的媒体卷。下一次动态回答生效，同一媒体卷重启后保留，两个引擎分开保存。试听本身不保存。优先级依次为 `--preset`、`BABYBOX_VOICE_PRESET`、界面保存的选择、默认柔和。比如 `python3 babybox.py --preset bright` 会锁定明快，此时仍能试听其他预设。移除命令行和环境变量的锁定，再用启动器重建容器即可恢复界面选择。两处同时操作发生冲突时，先“重新读取”。

**检查是否可用。** 在使用指南点 **检查本地服务**。工作台会分开标记听懂、回答和朗读。未启用或跳过不代表已通过，具体检查与隐私见[服务指南](studio/PROVIDERS_CN.md)。明细中的耗时是主机处理样本的时间。请在盒子上单独复核收音与外放。

**长度和发音。** 盒子每次向 `/speak` 发送的文字最多 60 个字符且不超过 256 个 UTF-8 字节。Studio 内部合成函数单独调用时最多 120 个字符。两者输出上限均为 20 秒。两种本地引擎先将数字转为中文，如“音量３０”读作“音量三十”。四位及更长数字逐位读，年份和序号适用。小数、量词和多音字仍需听审，不用于判定孩子读音。

## 自备本地模型

在 BabyBox 仓库根目录执行。以下示例用私有目录 `build-local/private`，部署时请替换成 Studio 容器只读挂载的宿主目录。若尚未创建，脚本会按当前用户创建权限为 0700 的目录。需让工作台运行用户具有必要的只读访问权限，不要放宽含密钥的目录权限。

```sh
python3 tools/models.py --dir build-local/private --asr --piper
```

`--asr` 安装普通话 [Vosk small-cn 0.22](https://alphacephei.com/vosk/models)（Apache-2.0）到 `vosk-model/`。只需要朗读时可省略它，使用默认 eSpeak NG 时可省略 `--piper`。脚本只安装数据文件，运行环境还需提供所选引擎的软件依赖。它校验固定 SHA-256，已有且匹配的文件会复用，冲突时停止并保留原文件。下载只访问模型分发站点，无需上传文字或录音。首次准备后，工作台运行时不调用下载工具。

若机器不能上网，可在其他机器备齐 `vosk-model-small-cn-0.22.zip`、`zh_CN-chaowen-medium.onnx` 和 `zh_CN-chaowen-medium.onnx.json`，放入同一个缓存目录。缓存只读，`--offline` 会禁止访问网络，即便缺文件也不会发起下载。仅使用已安装的模型时可以省略 `--cache`。

```sh
python3 tools/models.py --dir build-local/private --cache build-local/cache --offline --asr --piper
```

## 在局域网内使用 Piper

准备 [Piper 超文普通话 medium](https://huggingface.co/rhasspy/piper-voices/tree/main/zh/zh_CN/chaowen/medium) 的模型和元数据。将下载的 `zh_CN-chaowen-medium.onnx`、`zh_CN-chaowen-medium.onnx.json` 存放为工作台只读私有挂载下的 `voice.onnx`、`voice.onnx.json`。默认容器内路径如下，也可以修改为其他绝对路径，配置名始终在模型路径后追加 `.json`。

```dotenv
BABYBOX_VOICE=piper
BABYBOX_VOICE_PRESET=gentle
BABYBOX_PIPER_MODEL=/run/xiaote/voice.onnx
```

工作台运行环境需要 FFmpeg、NumPy、ONNX Runtime 和 pypinyin。可在单独的 Python 虚拟环境或自建镜像安装以下附加依赖。

```sh
python3 -m pip install numpy onnxruntime pypinyin==0.55.0
```

在已加载以上环境变量的工作台环境中，从 `tools/studio` 执行下列自检，不用接入设备。输出为字节数。音频为 16 kHz 单声道有符号 16 位小端 PCM，每秒 32,000 字节。

```sh
python3 -c "import tts; print(tts.provider(), len(tts.synthesize('小球滚下去啦。')))"
```

工作台使用普通话拼音与声调。中文、数字和常见标点有完整路径。部分外文、特殊符号和生僻字可能被略过，多音字识别也可能出错。需要准确练习的字词使用预先校对的课程读音索引。

## 可选的本地说话人

默认下载的超文模型只有一位说话人，三个预设调整语速。家庭管理员可另行添加来源可信、获准使用的普通话单人或多人模型。工作台不会下载额外音色。请先核实来源、授权及模型安全性，文件摘要只能检出内容变动。

1. 在私有目录（默认为 `~/.babybox/demo/private` 或 `~/.babybox/lan/private`）下新建 `voices/`，放入 `spring.onnx`、`spring.onnx.json` 和 `manifest.json`。请用普通文件，允许工作台读取，勿提交到仓库。
2. 按下例编写清单，将两个占位符替换为可信文件的 SHA-256 摘要（各 64 位小写十六进制）。说话人编号须与实际模型对应，单人模型只保留 0。显示名称请简短且不重复。
3. 执行 `BABYBOX_EXTRA_VOICES=1 python3 babybox.py --voice piper` 重建容器，保留原有的其他启动参数。在工作台分别选择说话人和语速试听。要保存选择，先移除 `--preset` 和 `BABYBOX_VOICE_PRESET`。锁定预设时固定使用超文。
4. 修改文件后重新创建工作台容器并检查。清单、文件或摘要不合格时，额外列表整体停用。已保存的说话人消失时，需要重新选择并保存，才能继续朗读新回答。

```json
{
  "version": 1,
  "models": [{
    "id": "spring",
    "modelSha256": "<SHA-256 of spring.onnx>",
    "configSha256": "<SHA-256 of spring.onnx.json>",
    "speakers": [{"id": 0, "name": "春天"}, {"id": 1, "name": "小雨"}]
  }]
}
```

**兼容范围**　最多 6 个模型，每个最多列出 12 位说话人。模型标识应符合 `[a-z][a-z0-9_]{0,15}`，且与文件主名一致。单文件 ONNX 不超过 96,000,000 字节，JSON 元数据不超过 64 KiB，清单不超过 16 KiB。要求 `zh_CN`、`pinyin`、与超文兼容的拼音和声调映射（每个音素对应一个整数），采样率 16、22.05 或 24 kHz。标准 Piper 输入为 `input`、`input_lengths`、`scales`，多人模型另需 int64 向量 `sid`。输出为单个浮点波形。工作台在首次使用时检查模型计算图。能列出名字仅代表通过了初步检查，仍须试听确认合成和读音。

## 一键离线重制设备素材

以下步骤仅供维护者。普通安装使用随仓库提供的音频。构建机应有 FFmpeg、NumPy、SciPy、Requests 与 ONNX Runtime。在 BabyBox 仓库根目录执行。已按上文安装模型时直接指定私有目录，无需复制或重命名文件。用启动器安装的家庭部署默认位于 `~/.babybox/lan/private`，本机演示默认位于 `~/.babybox/demo/private`。首次联网准备时运行 `python3 tools/models.py --dir build-local/private --piper`。已有历史构建缓存的维护者也可以指定包含 `chaowen.onnx` 和 `model.json` 的文件夹。

```sh
python3 tools/offline_voice.py --model-dir build-local/private
```

音频先写入临时目录。通过格式、设备分区预算、字词索引与首包一致性检查后，结果放在 `build-local/offline-voice/`。生成器不调用付费服务。重新生成全套课程耗时取决于 CPU，模型的随机性可能导致输出字节略有差异。某个音节无法可靠裁切时会停止，需针对该词核实发音，不能用空音频代替。

如需直接更新受版本管理的素材，在干净分支执行以下命令。它会重新生成，核验后再替换对应文件。提交前应复听本次实际生成的音频并复核文件差异，随应用与工作台一同更新。

```sh
python3 tools/offline_voice.py --model-dir build-local/private --apply
python3 tools/offline_voice.py --verify
python3 -m unittest discover tools -p 'test_offline_voice.py'
(cd tools/studio && python3 -m unittest test_lessons test_tts)
sh tests/run_lab_audio.sh
sh tests/run_reading.sh
```

`--verify` 对照 [资源清单](offline_voice.json) 检查音频指纹、额外文件、实验室通用包，以及固件首批九字与工作台字词包的一致性。该清单跟随素材提交。它用于发现误改或混入本机资源，发布前仍须审查清单自身的变更和构建产物。

## 来源与复现

- [识别自检样本](studio/album-sample.wav) 为本地 Piper 超文 `gentle` 预设合成“打开相册”的单声道 WAV（16 kHz、16 位），不含家庭录音。用已校验的本地模型运行 `tts.synthesize('打开相册', preset='gentle')`，将返回的 PCM 加 WAV 文件头即可重制。合成带随机性，替换样本前请重新跑真模型识别并更新 [voice_lab.py](studio/voice_lab.py) 中的摘要。

- `media/prompts/*.mp3`、`media/voices/star.mp3` 来自 [本地拼音脚本](offline_voice.py) 和 Piper 超文模型。录音提示末尾是程序合成的短提示音。
- `media/music/train.mp3` 是 [train.effects()](library/train.py) 用带固定种子的噪声生成的九秒车轮、轨道与蒸汽声。
- `media/lab.bin` 包含 13 句本地提示，第七条使用 [ding()](lab/make_audio.py) 生成的铃铛碰撞声。公开版只使用 LA01，不能把本机 LA02 扩展或私人称呼带入公开构建。
- 开发版还附带 `media/explore.bin`（从同一语音库生成的第二包 12 字）和 `media/hints.bin`（41 组[进阶口令](lab/hints.py)）。纸船故事在 Mosaico 上播放 `media/story.bin` 中的 [13 段固定旁白](lab/story_lines.py)，不随工作台音色设置改变。`studio/album-sample.wav` 是固定的本地 Piper 合成样本「打开相册」，由 `studio/voice_lab.py` 单独核对摘要。
- `media/reading.bin` 包含九个入门字和 13 条互动提示。工作台的 `studio/lesson_assets/voice.zip` 由 1,685 个带调拼音音频组成，覆盖 3,635 个字词。初版从上一个本地 Piper 音频库复用匹配的 1,684 段，按“捉迷藏”重制 `cang2`，同时剔除不再引用的读音。可选参数 `--reuse-bank` 只接受清单指定指纹的旧 Piper 包。完整重建无需旧文件。
- 模型和配置的 SHA-256 指纹列在 [offline_voice.json](offline_voice.json)。代码会核验它们。模型仓库标注 MIT，[OHF 语音数据集](https://github.com/OHF-Voice/voice-datasets) 标注 CC0。感谢该项目提供普通话语音数据。本仓库不包含模型权重、原始训练集或个人语音缓存。各类素材与第三方软件的许可分别适用。
- [eSpeak NG 命令说明](https://github.com/espeak-ng/espeak-ng/blob/master/src/espeak-ng.1.ronn) · [课程来源与字形许可](studio/LESSONS.zh-CN.md) · [实验室音频格式](lab/README.zh-CN.md) · [识字资源与验收](reading/README.zh-CN.md)

## 私人提示音

如需单独为家庭制作豆包版开机提示和留言示例，运行 `python3 tools/studio/prompts.py` 仅清点本地缓存。配置有权限使用的豆包音色和凭据后，显式追加 `--synthesize --max-new 13` 可授权合成至多 13 条缺失的提示，可能产生费用。工具仅暂存到 `build-local/doubao-prompts/`，不会修改设备正式素材。请勿提交个人缓存或私有音色的产物。

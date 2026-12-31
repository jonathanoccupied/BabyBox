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

更改部署环境变量后重建工作台容器或重启本地服务进程。无效配置和引擎故障会返回错误，不会改用收费供应商。动态朗读接受最多 120 个字符，设备音频上限 20 秒。长回复需缩短。

## 从启动器选择声音

在 BabyBox 根目录运行 `python3 babybox.py --preset bright` 选择明快的 eSpeak NG 预设。要使用本地神经网络语音和语音识别，可运行 `python3 babybox.py --offline-voice --preset gentle`。这两条命令都会启动工作台，实际朗读需要相应的设备和对话配置。家庭部署时在原有命令中保留 `--lan` 和主机地址。启动器通过命令行选项设置语音，直接部署工作台时才使用上表中的环境变量。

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

- `media/prompts/*.mp3`、`media/voices/star.mp3` 来自 [本地拼音脚本](offline_voice.py) 和 Piper 超文模型。录音提示末尾是程序合成的短提示音。
- `media/music/train.mp3` 是 [train.effects()](library/train.py) 用带固定种子的噪声生成的九秒车轮、轨道与蒸汽声。
- `media/lab.bin` 包含 13 句本地提示，第七条使用 [ding()](lab/make_audio.py) 生成的铃铛碰撞声。公开版只使用 LA01，不能把本机 LA02 扩展或私人称呼带入公开构建。
- `media/reading.bin` 包含九个入门字和 13 条互动提示。工作台的 `studio/lesson_assets/voice.zip` 由 1,685 个带调拼音音频组成，覆盖 3,635 个字词。初版从上一个本地 Piper 音频库复用匹配的 1,684 段，按“捉迷藏”重制 `cang2`，同时剔除不再引用的读音。可选参数 `--reuse-bank` 只接受清单指定指纹的旧 Piper 包。完整重建无需旧文件。
- 模型和配置的 SHA-256 指纹列在 [offline_voice.json](offline_voice.json)。代码会核验它们。模型仓库标注 MIT，[OHF 语音数据集](https://github.com/OHF-Voice/voice-datasets) 标注 CC0。感谢该项目提供普通话语音数据。本仓库不包含模型权重、原始训练集或个人语音缓存。各类素材与第三方软件的许可分别适用。
- [eSpeak NG 命令说明](https://github.com/espeak-ng/espeak-ng/blob/master/src/espeak-ng.1.ronn) · [课程来源与字形许可](studio/LESSONS.zh-CN.md) · [实验室音频格式](lab/README.zh-CN.md) · [识字资源与验收](reading/README.zh-CN.md)

## 私人提示音

如需单独为家庭制作豆包版开机提示和留言示例，运行 `python3 tools/studio/prompts.py` 仅清点本地缓存。配置有权限使用的豆包音色和凭据后，显式追加 `--synthesize --max-new 13` 可授权合成至多 13 条缺失的提示，可能产生费用。工具仅暂存到 `build-local/doubao-prompts/`，不会修改设备正式素材。请勿提交个人缓存或私有音色的产物。

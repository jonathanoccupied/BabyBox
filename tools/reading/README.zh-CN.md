# BabyBox · 小特识字资源

[English](README.md) · **简体中文**

开发版固件包含首组九字、第二组十二字、所有固定提示和插画，不需要在家庭工作台安装合成模型。字表、例词、笔画中线及离线语音的来源、许可和重制方法见[课程说明](../studio/LESSONS.zh-CN.md)。识字使用合成的普通话，不采集孩子的语音。

## 离线重建语音包

首批九字、13 条互动提示，以及全课程字词使用本地 Piper 超文普通话。按[离线生成指南](../VOICES.zh-CN.md)重制设备和 Studio 的配套音频，整个过程无需云账号。

## 可选的私人豆包语音包

下列命令都在 `projects/babybox` 运行。构建机需要 Python、NumPy、SciPy 和 Requests。工作台和设备只读取成品，答题时不连接语音服务。仓库里的现有资源不会因运行脚本而替换。此路径用于家庭私有部署。请勿将带私人音色的产物提交到公共仓库。

```sh
python3 tools/reading/make_audio.py --plan
python3 tools/reading/make_audio.py --course --plan
python3 tools/reading/make_audio.py
python3 tools/reading/make_audio.py --course
```

前两条只清点本机缓存文件，不读密钥、不联网、不写入。后两条只从缓存打包。缓存缺失或音频检查失败时会报错，既有成品不受影响。

- 默认先做“鱼山小兔猫水日月鸟”和 13 条固定提示，共 22 条，输出到 `build-local/reading/starter/`。字词库中其余读音保留现有录音。设备只需首包，后续新词由工作台同步。
- `--course` 在同一批 22 条的基础上补齐全课程。3,635 个字词按带调拼音共用 1,685 段录音，加 13 条提示，共 1,698 条。全量构建不依赖旧语音，输出到 `build-local/reading/course/`。
- `--max-bytes` 限制内置包大小，默认 240,000 字节。超出时检查过长的句子和前后静音，按设备分区余量设置上限，工具不会截断语音。

**按量计费的合成要另行获得授权。** 若已获对应范围授权，为当前进程提供 `DOUBAO_SPEECH_KEY` 和有权使用的 `BABYBOX_DOUBAO_SPEAKER`，同时给出 `--synthesize` 和 `--max-new N`。例如首批获准 22 条时使用 `python3 tools/reading/make_audio.py --synthesize --max-new 22`。完整课程在获得单独授权后增加 `--course` 并指定本次上限。只发送固定提示和课程字词，使用与实验室相同的 `studio.voice.SPEAKER`，不发送昵称、录音或学习记录。每次运行的上限只约束本次请求数。若达到上限仍有缺失，命令返回非零并报告余数。再次运行前核对剩余授权。

通过格式检查的原始音频逐条保存到 `build-local/reading-speech/`，按音色、文案和读音索引命名。重新运行优先复用缓存，遇到错误中止，不自动重试。原始录音、审核清单及密钥均不提交。不要同时启动多次合成。

### 核对读音与发布

每个暂存目录包含 `reading.bin`、`voice.zip` 和 `review.tsv`。审核表逐行列出目标读音、送入合成的文字、共用录音的字词、原始缓存文件名及编码字节数。用 `ffplay -nodisp -autoexit -f s16le -ar 16000 -ch_layout mono build-local/reading-speech/文件名.pcm` 逐条试听，运行前将占位符替换为表中的文件名。

按 `readings.tsv` 核对音调和轻声，尤其注意“鱼”和“余”同音、“雨”不同调、“音乐”和“快乐”里的“乐”读音不同，以及“小鸟”连读时的变调。词语整体合成。拼音用于索引与审核，脚本只发送文字，格式检查无法判定实际发音。若听到错误，先修正音表或更换经核验的同音代表字，再重建和复听。

```sh
python3 -B -m unittest discover -s tools/reading -p 'test*.py'
(cd tools/studio && python3 -B -m unittest test_lessons test_learning.LearningTest)
```

审核通过并确认版本后，按同一暂存目录成对更新 `media/reading.bin` 和 `tools/studio/lesson_assets/voice.zip`，再跑 `sh tests/run_reading.sh`、工作台测试和下面的模拟验收。内置包与工作台题包使用同一份录音，设备与服务各自构建发布。更换前保留旧包以便回退。

### 从固件媒体分区试听

构建完成后从 `build/library.bin` 取出真正上机的录音。下面的工具会通过 C 端资源读取、解压、拼接和采样率转换，验证内置题与源码资源完全相同，再导出一段含答错和鼓励的本地试听。

```sh
mkdir -p build-tests
d=components/app_hello
cc -std=c11 -Wall -Wextra -Werror -I"$d" tests/reading_audition.c "$d/library.c" "$d/reading/deck.c" -lz -o build-tests/reading_audition
build-tests/reading_audition build/library.bin build-tests/reading-audition.pcm
ffmpeg -v error -f s16le -ar 16000 -ac 1 -i build-tests/reading-audition.pcm build-tests/reading-audition.wav
```

首轮审音发现单独合成“乐”有时会读成 yuè，“喂”有时会读成接电话的语气。当前成品的 lè 和 wèi 分别取自同批“快乐”和“津津有味”的末字。“藏”在启蒙例词“捉迷藏”和“隐藏”中读 cáng。重新合成后必须复听，音频边界随批次而变。保留原始录音和审过的本机缓存，避免重复计费。

## 重建插图

从 `projects/babybox` 运行。需要 Python、Pillow 和 librsvg 的 `rsvg-convert`。示例使用解包到 `build-tests/lessons/package/` 的 [@iconify-json/noto 1.2.10](https://registry.npmjs.org/@iconify-json/noto/-/noto-1.2.10.tgz)。

```sh
rsvg-convert tools/reading/book.svg -o components/app_hello/ui/art/reading-book.png
rsvg-convert tools/reading/voice.svg -o components/app_hello/ui/art/reading-voice.png
python3 tools/reading/art.py build-tests/lessons/package/icons.json
sh tests/run_reading.sh
```

- `book.svg`、`voice.svg` 和 `fish.svg` 是项目自绘素材。其余插画由 [Noto Emoji](https://github.com/googlefonts/noto-emoji) 的 SVG 转换，版权归 Google Inc.，遵循 [Apache License 2.0](Apache-2.0.txt)。`art.txt` 记录图标和字词的对应关系。制作时合成浅色底，调整大小，量化到 16 色并以 RGB565 调色板和游程编码保存为 `pictures.bin`。数字和大小对比在画布上直接绘制。
- 系统更新包里的 library 可用 `REZ1` 加 32 位小端原始长度和 zlib 数据无损存储整个 `RE01`，上限 512 KiB。设备兼容原版，首次打开时在 PSRAM 解压并校验。旧固件不支持压缩包，因此发布时应同步更新固件和内置资源。
- `media/reading.bin` 由 `RE01`、首包字节数、[HZ01 题包](../../components/app_link/README.md) 和 13 条提示依次组成。每条提示前有 32 位小端长度。顺序和 `reading/game.c` 保持一致。更改图标、语音、题包或固件后重新构建系统更新包，检查主应用、library 和 ui_apps 容量，不更新 messages 分区。
- 课程中线及音频保存在 `tools/studio/lesson_assets/`。家庭工作台每次提供一小组字词。每轮开始时读取完整快照，答题过程中更新不会改变当前选项。

## 模拟验收

在仓库根目录使用新的模拟器进程，保持下面的题包路径为空。两项测试仅在本机交换数据，不使用真实配对。模拟器首次开机先运行第一项，第二项会验证第一项保存的三条结果和后续字词。最后运行常规媒体回归。

```sh
export BABYBOX_SIM_DECK="$PWD/projects/babybox/build-tests/reading-demo.hz"
export BABYBOX_SIM_ANSWERS="$PWD/projects/babybox/build-tests/reading-answers.tsv"
python3 mosaico.py project sim --project projects/babybox --interactive
```

另开终端，进入 `projects/babybox`，将地址替换成模拟器输出的本机地址。

```sh
python3 tests/reading_touch.py --url http://127.0.0.1:3222/
python3 tests/reading_progress.py --url http://127.0.0.1:3222/
python3 tests/touch.py --url http://127.0.0.1:3222/
```

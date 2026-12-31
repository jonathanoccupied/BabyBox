# BabyBox · 版权与第三方资源

[English](THIRD_PARTY.md) · **简体中文**

[项目首页](README.zh-CN.md) · [Apache License 2.0](LICENSE) · [署名](NOTICE) · [课程来源](tools/studio/LESSONS.zh-CN.md) · [语音与复现](tools/VOICES.zh-CN.md)

Copyright 2026 BabyBox contributors。项目自有代码、文档、原创插画和自行编写的教学示例采用 [Apache-2.0](LICENSE)。各文件保留的版权、许可和下列第三方条款继续适用。BabyBox 是独立的社区项目。硬件、产品商标和各家服务名称归各自权利人所有。

**English summary** — Original BabyBox code and documentation use Apache-2.0. Bundled fonts, stroke data and artwork retain the notices linked below. The firmware build pulls dependencies with hardware restrictions. Keep the notices and license texts with redistributions and check the exact components you ship.

## 随源码提供的内容

| 内容 | 来源、改动和许可 |
| --- | --- |
| 识字课程 | [课程表和例句](tools/studio/lesson_assets/course.tsv)按家庭场景编排。参考 2013 年《通用规范汉字表》的[一级字表转录](https://github.com/shengdoushi/common-standard-chinese-characters-table/blob/master/level-1.txt)选字，外部字表及课标原文不在本项目的授权范围内。[读音表](tools/studio/lesson_assets/readings.tsv)由 [pypinyin 0.55.0](https://github.com/mozillazg/python-pinyin)（MIT）辅助标注，随后按例词修订。 |
| 笔画中线 | [Hanzi Writer Data 2.0.1](https://github.com/chanind/hanzi-writer-data) 源于 [Make Me a Hanzi](https://github.com/skishore/makemeahanzi)。Copyright © 1999 Arphic Technology Co., Ltd. 2026-12-31 提取 3,000 个汉字的中线，保留笔序并转换为左上原点的 8 位坐标。修改后的[中线数据](tools/studio/lesson_assets/medians.tsv)及其在 `media/reading.bin` 和下发题包中的对应数据继续使用 [Arphic Public License](tools/studio/lesson_assets/ARPHICPL.TXT)。一并提供[转换程序](tools/studio/make_lessons.py)。再分发时附完整、未经改动的许可和修改记录，并让接收者可按同一许可获取修改后的中线数据。 |
| 识字插图 | `components/app_hello/reading/pictures.bin` 含 Google Inc. 的 [Noto Emoji SVG](https://github.com/googlefonts/noto-emoji#license)，通过 [Iconify Noto 1.2.10](https://www.npmjs.com/package/@iconify-json/noto/v/1.2.10) 取用。按[映射表](tools/reading/art.txt)选取图像，[转换工具](tools/reading/art.py)合成浅色背景、缩放、量化为 16 色并压缩成 RGB565 调色板和游程数据。保留 [Apache-2.0](tools/reading/Apache-2.0.txt)。[小鱼](tools/reading/fish.svg)、[书](tools/reading/book.svg)和[朗读按钮](tools/reading/voice.svg)为自绘图形。 |
| 拉丁字体 | [DejaVu Sans 与 Bold](components/app_hello/ui/fonts/) 随附 [Bitstream Vera 许可与商标声明](components/app_hello/ui/fonts/LICENSE)。Copyright © 2003 Bitstream, Inc.，DejaVu 修改部分置于公有领域。 |
| 中文字幕 | `components/app_hello/captions/zh24.bin` 是从 LVGL 内的 Adobe Source Han Sans SC Normal [提取并栅格化](components/app_hello/captions/make_font.py)的子集。Copyright 2014–2021 Adobe，保留字体名称 Source。字库沿用 [SIL Open Font License 1.1](components/app_hello/captions/OFL.txt)。 |
| 画面与音效 | [界面矢量图](tools/art/)与[小熊渲染器](tools/bear/render.cpp)提供相应素材的制作源文件。[火车封面](components/app_hello/ui/art/train.png)沿用原项目素材。[火车动画及音效](tools/library/train.py)用程序绘制场景并合成车轮、轨道和蒸汽声。[实验室铃声](tools/lab/make_audio.py)与[录音提示音](tools/offline_voice.py)也由程序合成。 |

## 普通话语音和可下载模型

随仓库提供的是生成后的声音。本地 Piper 生成的[识别测试句](tools/studio/album-sample.wav)由 [voice_lab.py](tools/studio/voice_lab.py) 校验。提示、示例、实验室的 13 条基础与 41 条进阶语音、13 段纸船故事旁白、两包识字与 1,685 条字词语音的文件指纹见[资源清单](tools/offline_voice.json)。[离线生成器](tools/offline_voice.py)使用 [Piper 超文普通话 medium](https://huggingface.co/rhasspy/piper-voices/tree/main/zh/zh_CN/chaowen/medium) 的 ONNX 模型。感谢 [Open Home Foundation 的语音数据集](https://github.com/OHF-Voice/voice-datasets)及贡献者。

- [Piper Voices 仓库](https://huggingface.co/rhasspy/piper-voices)标注 MIT。[超文模型卡](https://huggingface.co/rhasspy/piper-voices/blob/main/zh/zh_CN/chaowen/medium/MODEL_CARD)说明普通话训练数据集采用 CC0，模型从 Hi-Fi TTS 92 基础模型微调。数据集的 CC0 标记只说明该数据集的许可。模型权重、训练录音和第三方的声音权益各自独立。
- 可选的 [Vosk API](https://github.com/alphacep/vosk-api) 与 [vosk-model-small-cn-0.22](https://alphacephei.com/vosk/models) 均标注 Apache-2.0。模型列表中的其他项目可能采用不同许可。
- 上述模型权重由[安装工具](tools/models.py)按需获取并校验，未随源码分发。自行导入的音色、家庭录音和云端生成内容须按相应授权和服务条款使用，请勿直接提交。

## 构建设备时

[组件清单](main/idf_component.yml)记录直接依赖。应用的显示、配置、主逻辑、模拟器和设备入口包含或改编了 [ESP-Mosaico Hello World 模板](https://github.com/esp-mosaico/esp-mosaico-utils/tree/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1/mosaico-tools/templates/hello_world)中标明 Apache-2.0 的源文件。BabyBox 对显示、应用逻辑、模拟器和设备入口做了修改。

| 依赖 | 适用说明 |
| --- | --- |
| [ESP-IDF](https://github.com/espressif/esp-idf)、[ESP-Mosaico BSP](https://github.com/esp-mosaico/esp-mosaico-bsp)、[ESP-Iris](https://github.com/esp-mosaico/esp-mosaico-utils/tree/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1/ESP-Iris/components/esp_iris) | 主要采用 Apache-2.0，个别组件、预编译库和依赖另有声明。[上游许可范围](https://github.com/esp-mosaico/esp-mosaico-utils/blob/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1/LICENSES.md)明确区分 ESP-Iris、Recovery 和主机工具。这里的授权不延伸到 Recovery 或整个工具仓库。 |
| [ESP-GSP 1.5.1](https://components.espressif.com/components/espressif/esp-gsp/versions/1.5.1/license) 与 [ESP-SR 2.6.2](https://components.espressif.com/components/espressif/esp-sr/versions/2.6.2/license) | 两者的授权面向乐鑫产品。ESP-GSP 明确禁止为非乐鑫产品再分发。请保留各自完整版权和许可声明，移植到其他硬件时重新选择相关依赖。 |
| [LVGL 9.5.0](https://github.com/lvgl/lvgl/tree/v9.5.0) 与 [ESP LittleFS 1.23.4](https://github.com/joltwallet/esp_littlefs) | LVGL 和 LittleFS 适配层为 MIT，底层 [littlefs](https://github.com/littlefs-project/littlefs) 为 BSD-3-Clause。独立字体和图像另见上表。 |

## 分发工作台或固件时

[工作台镜像配方](tools/studio/Dockerfile)引入额外程序，包括 [eSpeak NG](https://github.com/espeak-ng/espeak-ng)（GPL-3.0-or-later）、[FFmpeg](https://ffmpeg.org/legal.html)（依构建选项适用 LGPL 或 GPL）、[pyvips](https://github.com/libvips/pyvips)（MIT）与 [libvips](https://github.com/libvips/libvips)（LGPL-2.1-or-later）。可选模型运行时及镜像基础系统还会引入其他依赖。

发布固件、可执行程序或容器镜像前，请按实际构建的版本和选项另行清点直接与间接依赖。随包保留适用的许可、版权、修改记录及署名，并履行对应的源码提供义务。此页记录源码仓库中的主要来源，不替代特定二进制包的许可清单。

# BabyBox · Licenses and credits

**English** · [简体中文](THIRD_PARTY.zh-CN.md)

[Home](README.md) · [Apache License 2.0](LICENSE) · [Notices](NOTICE) · [Course sources](tools/studio/LESSONS.md) · [Reproducing the audio](tools/VOICES.md)

Copyright 2026 BabyBox contributors. BabyBox's original code, documentation, illustrations and teaching examples use [Apache-2.0](LICENSE). Individual files retain their copyright notices and licenses. The following third-party terms also apply. BabyBox is an independent community project. Hardware and service names and trademarks belong to their respective owners.

## Materials in the repository

| Material | Source, changes and license |
| --- | --- |
| Reading course | The [course and example sentences](tools/studio/lesson_assets/course.tsv) group words by family activities. The selection draws on a [transcription of the first tier](https://github.com/shengdoushi/common-standard-chinese-characters-table/blob/master/level-1.txt) of the 2013 Table of General Standard Chinese Characters. External tables and curriculum standards are outside the project license. We used [pypinyin 0.55.0](https://github.com/mozillazg/python-pinyin) (MIT) to help annotate the [pronunciation table](tools/studio/lesson_assets/readings.tsv), then revised readings in context. |
| Stroke medians | [Hanzi Writer Data 2.0.1](https://github.com/chanind/hanzi-writer-data) derives from [Make Me a Hanzi](https://github.com/skishore/makemeahanzi). Copyright © 1999 Arphic Technology Co., Ltd. On 2026-12-31, BabyBox extracted the medians of 3,000 characters and converted them to 8-bit coordinates with a top-left origin, preserving stroke order. The [modified medians](tools/studio/lesson_assets/medians.tsv) and their equivalents in `media/reading.bin` and downloaded lesson packs retain the [Arphic Public License](tools/studio/lesson_assets/ARPHICPL.TXT). The [conversion tool](tools/studio/make_lessons.py) is included. When redistributing, include the entire unmodified license and the change record, and make the modified medians available to recipients under the same license. |
| Reading illustrations | `components/app_hello/reading/pictures.bin` contains [Noto Emoji SVGs](https://github.com/googlefonts/noto-emoji#license) by Google Inc., obtained through [Iconify Noto 1.2.10](https://www.npmjs.com/package/@iconify-json/noto/v/1.2.10). The [converter](tools/reading/art.py) selects images using a [mapping table](tools/reading/art.txt), adds a light background, resizes them and encodes 16 colors as an RGB565 palette and run-length data. The artwork retains [Apache-2.0](tools/reading/Apache-2.0.txt). The [fish](tools/reading/fish.svg), [book](tools/reading/book.svg) and [speaker](tools/reading/voice.svg) are original drawings. |
| Latin type | [DejaVu Sans and Bold](components/app_hello/ui/fonts/) include the [Bitstream Vera license and trademark notices](components/app_hello/ui/fonts/LICENSE). Copyright © 2003 Bitstream, Inc. DejaVu changes are in the public domain. |
| Chinese captions | `components/app_hello/captions/zh24.bin` is a [rasterized subset](components/app_hello/captions/make_font.py) of Adobe Source Han Sans SC Normal from LVGL. Copyright 2014–2021 Adobe. Reserved Font Name Source. The font retains the [SIL Open Font License 1.1](components/app_hello/captions/OFL.txt). |
| Artwork and effects | The [interface vectors](tools/art/) and [bear renderer](tools/bear/render.cpp) provide the artwork sources. The [train cover](components/app_hello/ui/art/train.png) comes from the original project. The [train generator](tools/library/train.py) draws the scene and synthesizes wheel, rail and steam sounds. Code generates the [lab bell](tools/lab/make_audio.py) and [recording cues](tools/offline_voice.py). |

## Mandarin speech and downloadable models

The repository ships generated speech. The local Piper [recognition sample](tools/studio/album-sample.wav) is checked separately by [voice_lab.py](tools/studio/voice_lab.py). The [asset manifest](tools/offline_voice.json) records fingerprints for prompts, samples, 13 basic and 41 advanced lab clips, 13 paper boat story clips, both reading packs and 1,685 vocabulary clips. The [offline generator](tools/offline_voice.py) uses the [Piper Chaowen Mandarin medium](https://huggingface.co/rhasspy/piper-voices/tree/main/zh/zh_CN/chaowen/medium) ONNX model. Thanks to the [Open Home Foundation voice dataset](https://github.com/OHF-Voice/voice-datasets) contributors.

- [Piper Voices](https://huggingface.co/rhasspy/piper-voices) lists MIT. The [Chaowen model card](https://huggingface.co/rhasspy/piper-voices/blob/main/zh/zh_CN/chaowen/medium/MODEL_CARD) lists CC0 for the Mandarin training dataset and describes fine-tuning from the Hi-Fi TTS 92 base model. The CC0 label applies to that dataset. Model weights, recordings and voice rights have separate terms.
- The optional [Vosk API](https://github.com/alphacep/vosk-api) and [vosk-model-small-cn-0.22](https://alphacephei.com/vosk/models) list Apache-2.0. Other models may use different licenses.
- The [installer](tools/models.py) downloads and verifies weights on request. The repository excludes the weights. Check permissions for custom voices, family recordings and cloud-generated content. Keep these out of contributions.

## Firmware dependencies

The [component manifest](main/idf_component.yml) lists direct dependencies. Display, configuration, application logic, simulator and device startup code include or adapt Apache-2.0 files from the [ESP-Mosaico Hello World template](https://github.com/esp-mosaico/esp-mosaico-utils/tree/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1/mosaico-tools/templates/hello_world). BabyBox modified display, application logic, simulation and device startup.

| Component | Terms |
| --- | --- |
| [ESP-IDF](https://github.com/espressif/esp-idf), [ESP-Mosaico BSP](https://github.com/esp-mosaico/esp-mosaico-bsp) and [ESP-Iris](https://github.com/esp-mosaico/esp-mosaico-utils/tree/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1/ESP-Iris/components/esp_iris) | Mostly Apache-2.0. Some components, prebuilt libraries and dependencies have separate notices. The [upstream licensing guide](https://github.com/esp-mosaico/esp-mosaico-utils/blob/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1/LICENSES.md) distinguishes ESP-Iris, Recovery and host tools. The project license does not extend to Recovery or the entire tools repository. |
| [ESP-GSP 1.5.1](https://components.espressif.com/components/espressif/esp-gsp/versions/1.5.1/license) and [ESP-SR 2.6.2](https://components.espressif.com/components/espressif/esp-sr/versions/2.6.2/license) | Licensed for Espressif products. ESP-GSP explicitly prohibits redistribution for non-Espressif products. Retain the full copyright and license notices and review alternatives before porting to other hardware. |
| [LVGL 9.5.0](https://github.com/lvgl/lvgl/tree/v9.5.0) and [ESP LittleFS 1.23.4](https://github.com/joltwallet/esp_littlefs) | LVGL and the LittleFS adapter use MIT. The underlying [littlefs](https://github.com/littlefs-project/littlefs) uses BSD-3-Clause. See the separate font and image notices above. |

## Distributing Studio or firmware

The [Studio Dockerfile](tools/studio/Dockerfile) adds [eSpeak NG](https://github.com/espeak-ng/espeak-ng) (GPL-3.0-or-later), [FFmpeg](https://ffmpeg.org/legal.html) (LGPL or GPL depending on the build), [pyvips](https://github.com/libvips/pyvips) (MIT) and [libvips](https://github.com/libvips/libvips) (LGPL-2.1-or-later). Optional model runtimes and the base image introduce further dependencies.

Before redistributing firmware, executables or images, inventory the direct and transitive dependencies in that specific build. Include the applicable licenses, copyrights, modification notices and credits. Meet any corresponding source requirements. This page covers the main sources in this repository. Each binary distribution needs its own inventory.

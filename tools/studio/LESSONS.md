# BabyBox · Learning Chinese characters

**English** · [简体中文](LESSONS.zh-CN.md)

Each round has three questions. When children meet a character for the first time, they hear it and choose between two characters. A wrong choice turns gray. They can listen again and try the other option. Once they choose correctly, the strokes appear one by one. Children can follow along with a finger. There is no tracing requirement, time limit or daily quota.

In the parent view, **独立** (independent) means the child picked the right answer on the first try for that question. Recognizing a character right after seeing it is different from remembering it the next day. Look at the review rounds a few days later, or ask your child to find a familiar character in a picture book or on a street sign.

## Learning path

| Stage | New characters | Total characters | Words and phrases to unlock | Try together |
| --- | ---: | ---: | ---: | --- |
| 看图启蒙 · Picture words | 49 | 49 | 31 | Say 鱼 (fish) while looking at a fish, then look for 小鱼 (little fish). |
| 生活识字 · Everyday life | 120 | 169 | 135 | Find 米 (rice) in the kitchen and say 洗手 (wash your hands) before a meal. |
| 幼小衔接 · Starting school | 156 | 325 | 141 | Make a sentence with familiar characters or draw what it means. |
| 小学一二年级 · Grades 1–2 | 1,275 | 1,600 | 169 | Find shared character components in a picture book and combine known characters into words. |
| 小学三四年级 · Grades 3–4 | 900 | 2,500 | 122 | Look for examples of 热胀冷缩 (expansion and contraction with temperature) and share a 猜想 (prediction). |
| 小学五六年级 · Grades 5–6 | 500 | 3,000 | 37 | Describe the scene that comes to mind when reading 细雨绵绵 (a steady drizzle). |

Follow your child's familiarity with the characters. Stage names organize content. There is no preschool literacy target. Talk, look for objects, observe and read together. The device supports listening, recognition, stroke order demonstrations and review. It does not assess handwriting, oral reading or comprehension. Only some early characters have illustrations. For more abstract ones, use the example words in Studio to discuss how a character works in a sentence.

The course draws on the [language section of the guidelines for learning and development for ages 3–6](https://www.moe.gov.cn/jyb_xwfb/xw_zt/moe_357/jyzt_2015nztzl/xueqianjiaoyu/yaowen/202104/W020210820338905908083.pdf#page=23) and the [literacy and writing requirements and appendices of the 2022 compulsory education Chinese curriculum standards](https://www.moe.gov.cn/srcsite/A26/s8001/202204/W020220420582344386456.pdf#page=27). Characters were selected from a [digital transcription of the Level 1 list in the Table of General Standard Chinese Characters](https://github.com/shengdoushi/common-standard-chinese-characters-table/blob/master/level-1.txt). BabyBox supplies its own themes, sequence and examples. The course does not follow the standards or individual textbook volumes character for character.

## Course assets

The course runs with the Python standard library and the adjacent `lesson_assets/` directory. The offline starter pack presents 鱼山小兔猫水日月鸟 in that order. Studio uses the learning history to select the next batch. A phrase becomes eligible once the child has answered independently for every character in it. See [learning.py](learning.py) and [device synchronization](../../components/app_link/README.md).

- `course.tsv` has one entry per line with tab-separated fields for the item, stage, theme and example. Each item contains up to four simplified Chinese characters. Single characters come first. Every character in a phrase must already be listed. The item itself identifies learning records, so preserve it when correcting examples or pinyin.
- `readings.tsv` lists a Mandarin reading for each item. Pinyin uses tone numbers, with 5 for the neutral tone. Phrases account for context-dependent readings and some tone changes, as in 快乐 and 音乐. The readings index audio and exclude homophones from the answer choices. The device does not test pinyin spelling. Single characters generally have one common reading. [pypinyin 0.55.0](https://github.com/mozillazg/python-pinyin) helped annotate the table, with adjustments for example words. To correct a pronunciation or tone change, edit the corresponding line, regenerate the audio and listen again.
- `medians.tsv` contains separate stroke centerline data adapted from [Hanzi Writer Data 2.0.1](https://github.com/chanind/hanzi-writer-data) and [Make Me a Hanzi](https://github.com/skishore/makemeahanzi). Copyright © 1999 Arphic Technology Co., Ltd. See [ARPHICPL.TXT](lesson_assets/ARPHICPL.TXT) for the original license and redistribution conditions. On 2026-12-31 the project extracted selected centerlines and converted each point to 8-bit coordinates with a top-left origin, preserving stroke order. The modified data retains the Arphic Public License and ships with this document and the conversion code. The paths may differ from standard regular-script tracing sheets. For 鱼, the starting stroke and sequence of eight strokes were checked against the [standard for stroke order of general standard Chinese characters](https://www.fjbu.edu.cn/tpz/pdf/2022090902.pdf). All characters passed structural checks, but individual manual review is incomplete.
- `voice.zip` contains 1,685 mono 8 kHz G.711 μ-law clips indexed by pinyin with tones. Fixed prompts and course items use [Piper Chaowen Mandarin](https://huggingface.co/rhasspy/piper-voices/tree/main/zh/zh_CN/chaowen/medium) locally. Audio for the nine starter characters matches Studio byte for byte. The [model card](https://huggingface.co/rhasspy/piper-voices/raw/main/zh/zh_CN/chaowen/medium/MODEL_CARD) identifies the training dataset as CC0. Release assets contain no children's recordings or device information. Some synthesized clips still need individual listening checks.

## Rebuild and verify

Use the [offline generator](../VOICES.md) for public releases. It rebuilds lab prompts, startup examples, the starter reading pack and Studio's course audio together.

### Optional private voice packs

[tools/reading/make_audio.py](../reading/make_audio.py) is for private builds using a Doubao voice you supply. See the [starter pack, full course and pronunciation review workflow](../reading/README.md). By default the script reads cached files, writes to a staging directory and stops if any input is missing. Metered synthesis requires prior approval, explicit activation and a request limit. Existing assets keep working until you review and replace them. The NAS does not need a synthesis model for playback.

Run the offline inventory and tests from `projects/babybox/tools/studio`.

```sh
python3 ../reading/make_audio.py --plan
python3 ../reading/make_audio.py --course --plan
python3 -B -m unittest -v test_lessons test_learning.LearningTest
```

At runtime, `lessons.pack` still reads `lesson_assets/voice.zip`. Both generations share the reading index and HZ01 format. A staged starter bank replaces only nine readings and inherits the rest from the current release. A staged full bank comes entirely from the private voice cache. Studio's outgoing question packs change only after you deploy the reviewed bank.

### Rebuild stroke centerlines or reproduce the original Piper bank

This workflow is for rebuilding centerlines or reproducing early audio. By default the script builds only centerlines. Pass `--legacy-piper` to run the historical model. Both outputs go to `../../build-local/reading/legacy/` without overwriting Studio's production assets. For centerlines alone, follow step 2 and the first command in step 4.

1. In an isolated environment install NumPy, SciPy and ONNX Runtime. The build environment uses versions 2.3.5, 1.18.0 and 1.27.0 respectively.
2. Download [Hanzi Writer Data 2.0.1](https://registry.npmjs.org/hanzi-writer-data/-/hanzi-writer-data-2.0.1.tgz) into `../../build-tests/literacy-materials/`. Verify SHA-256 `72baf3d82b114e60d6e40ea05f24d2262a05cd39d544e2f322ba2fceb7beff15` before unpacking it to get files such as `package/鱼.json`.
3. Download `zh_CN-chaowen-medium.onnx` and `zh_CN-chaowen-medium.onnx.json` from the Piper model directory above. Save them in the same materials directory as `chaowen.onnx` and `model.json`. The script checks both SHA-256 digests before use.
4. Run the commands below. Speech synthesis can vary slightly. Check failed syllables individually. If starter audio or common prompts change, regenerate the built-in pack and check the device partition budget.

```sh
python3 make_lessons.py ../../build-tests/literacy-materials
python3 make_lessons.py ../../build-tests/literacy-materials --legacy-piper
python3 -m unittest -v test_lessons test_learning
```

`test_lessons` reads the entire table in device format. It checks ordering of characters and phrases, stroke counts and coordinate lengths, valid readings and audio, review flags, starter pack order and invalid input handling. Sample pronunciations and stroke orders by hand to judge their suitability for teaching.

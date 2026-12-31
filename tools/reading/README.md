# BabyBox · Chinese reading assets

**English** · [简体中文](README.zh-CN.md)

The development build includes the first nine characters, a second pack of twelve, all fixed prompts and the illustrations. The home Studio needs no synthesis model for these activities. See the [course notes](../studio/LESSONS.md) for the sources, licenses and rebuild steps for the character list, example words, stroke centerlines and offline audio. Reading activities play synthesized Mandarin without recording children.

## Rebuild audio offline

The nine starter characters, 13 interactive prompts and the full course use the local Piper Chaowen Mandarin voice. Follow the [offline generation guide](../VOICES.md) to rebuild matching audio for the device and Studio. No cloud account is needed.

## Optional private Doubao voice pack

Run the following commands from `projects/babybox`. The build machine needs Python, NumPy, SciPy and Requests. Studio and the device read only the finished assets. Answering a question never calls a speech service. These scripts leave existing repository assets intact. Use this workflow only for private family deployments. Never commit output containing private voices to a public repository.

```sh
python3 tools/reading/make_audio.py --plan
python3 tools/reading/make_audio.py --course --plan
python3 tools/reading/make_audio.py
python3 tools/reading/make_audio.py --course
```

The first two commands inventory local cache files without reading keys, accessing the network or writing files. The other two pack cached files only. Missing clips or failed audio checks produce an error and leave existing assets intact.

- By default the script builds 22 clips (the nine characters 鱼山小兔猫水日月鸟 plus 13 fixed prompts) in `build-local/reading/starter/`. Other pronunciations in the bank retain their current recordings. The device only needs the starter pack. Studio syncs new words later.
- `--course` extends the same 22 clips to the entire course. The 3,635 items share 1,685 recordings indexed by pinyin and tone. The 13 prompts bring the total to 1,698 clips. A full build needs no previous bank and writes to `build-local/reading/course/`.
- `--max-bytes` sets the built-in pack size limit, 240,000 bytes by default. If the pack is too large, check long sentences and leading or trailing silence. Set the limit to fit the device partition. The tool never truncates speech.

**Get separate approval for metered synthesis.** Once the scope is approved, set `DOUBAO_SPEECH_KEY` and an authorized `BABYBOX_DOUBAO_SPEAKER` for the current process. Supply both `--synthesize` and `--max-new N`. For example, if you have approval for the 22 starter clips, use `python3 tools/reading/make_audio.py --synthesize --max-new 22`. For the full course, obtain separate approval, add `--course` and specify the limit for this run.

The script uses the same `studio.voice.SPEAKER` as the lab. It sends only fixed prompts and course items, excluding nicknames, recordings and learning history. The request limit applies to a single run. If clips are still missing at the limit, the command exits with a nonzero status and reports the remaining count. Check how many requests you still have approval for before running it again.

The script saves each raw recording that passes format checks in `build-local/reading-speech/`, naming files by voice, text and reading index. Subsequent runs prefer cached audio. Errors stop the process without automatic retries. Never commit raw recordings, review sheets or keys. Run only one synthesis process at a time.

### Review pronunciations and release

Each staging directory contains `reading.bin`, `voice.zip` and `review.tsv`. Each row in the review sheet lists the target pronunciation, synthesis text, items sharing the recording, raw cache filename and encoded size in bytes. Listen to each clip with `ffplay -nodisp -autoexit -f s16le -ar 16000 -ch_layout mono build-local/reading-speech/文件名.pcm`. Replace the placeholder filename with the one from the sheet.

Compare tones and neutral tones with `readings.tsv`. Listen for the matching sounds of 鱼 and 余, the different tone of 雨, the two readings of 乐 in 音乐 and 快乐, and the tone change in 小鸟 when spoken together. The script synthesizes phrases as units and sends only text. Pinyin supports indexing and review. Format checks cannot verify pronunciation. If something sounds wrong, correct the table or choose a verified homophone as the representative character. Rebuild and listen again.

```sh
python3 -B -m unittest discover -s tools/reading -p 'test*.py'
(cd tools/studio && python3 -B -m unittest test_lessons test_learning.LearningTest)
```

After review and version confirmation, update `media/reading.bin` and `tools/studio/lesson_assets/voice.zip` as a pair from the same staging directory. Run `sh tests/run_reading.sh`, the Studio tests and the simulator checks below. The built-in pack and Studio's question packs share recordings, but the device and service build and ship separately. Keep the old pair for rollback.

### Listen to the firmware media partition

After building, extract the actual device audio from `build/library.bin`. The tool below uses the C resource reader, decompressor, audio concatenation and sample-rate conversion. It checks that built-in questions match the source assets exactly and exports a local sample that includes an incorrect answer and encouragement.

```sh
mkdir -p build-tests
d=components/app_hello
cc -std=c11 -Wall -Wextra -Werror -I"$d" tests/reading_audition.c "$d/library.c" "$d/reading/deck.c" -lz -o build-tests/reading_audition
build-tests/reading_audition build/library.bin build-tests/reading-audition.pcm
ffmpeg -v error -f s16le -ar 16000 -ac 1 -i build-tests/reading-audition.pcm build-tests/reading-audition.wav
```

In the first listening review, synthesizing 乐 alone sometimes produced *yuè* and 喂 sometimes sounded like a telephone greeting. The current *lè* and *wèi* clips come from the final characters of 快乐 and 津津有味 in the same batch. 藏 is pronounced *cáng* in the early examples 捉迷藏 and 隐藏. Listen again after regenerating audio because clip boundaries vary between batches. Keep raw recordings and reviewed local caches private to avoid paying for them twice.

## Rebuild the illustrations

Run from `projects/babybox` with Python, Pillow and librsvg's `rsvg-convert`. This example uses [@iconify-json/noto 1.2.10](https://registry.npmjs.org/@iconify-json/noto/-/noto-1.2.10.tgz) unpacked into `build-tests/lessons/package/`.

```sh
rsvg-convert tools/reading/book.svg -o components/app_hello/ui/art/reading-book.png
rsvg-convert tools/reading/voice.svg -o components/app_hello/ui/art/reading-voice.png
python3 tools/reading/art.py build-tests/lessons/package/icons.json
sh tests/run_reading.sh
```

- The project created `book.svg`, `voice.svg` and `fish.svg`. Other illustrations come from [Noto Emoji](https://github.com/googlefonts/noto-emoji) SVGs, copyright Google Inc., under the [Apache License 2.0](Apache-2.0.txt). `art.txt` maps icons to items. The build composites a light background, resizes each image, quantizes it to 16 colors and saves `pictures.bin` with an RGB565 palette and run-length encoding. Numbers and size comparisons are drawn directly on the canvas.
- The system update's library can store a complete `RE01` resource losslessly using `REZ1`, a 32-bit little-endian uncompressed length and zlib data. The limit is 512 KiB. The device accepts the original format as well and decompresses and checks the compressed resource in PSRAM on first use. Older firmware cannot read compressed packs. Release firmware and built-in resources together.
- `media/reading.bin` contains `RE01`, the starter size in bytes, the [HZ01 question pack](../../components/app_link/README.md) and 13 prompts, in that order. Each prompt has a 32-bit little-endian length prefix. Keep prompt order aligned with `reading/game.c`. Rebuild the system update after changing icons, audio, questions or firmware. Check the main app, library and ui_apps capacities. Leave the messages partition untouched.
- Stroke centerlines and audio live in `tools/studio/lesson_assets/`. Studio sends a small group of items at a time. Each round reads a complete snapshot at the start, so updates during a question leave its answer choices unchanged.

## Simulator checks

From the SDK workspace root, launch a fresh simulator with no existing question pack at the path below. Both reading tests exchange data locally without real device pairing. Run the first test on the simulator's first boot. The second checks the three saved results and the next items. Finish with the usual media regression test.

```sh
export BABYBOX_SIM_DECK="$PWD/projects/babybox/build-tests/reading-demo.hz"
export BABYBOX_SIM_ANSWERS="$PWD/projects/babybox/build-tests/reading-answers.tsv"
python3 mosaico.py project sim --project projects/babybox --interactive
```

Open another terminal in `projects/babybox`. Replace the URL with the local address printed by the simulator.

```sh
python3 tests/reading_touch.py --url http://127.0.0.1:3222/
python3 tests/reading_progress.py --url http://127.0.0.1:3222/
python3 tests/touch.py --url http://127.0.0.1:3222/
```

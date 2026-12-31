# BabyBox · Voices and offline speech

**English** · [简体中文](VOICES.zh-CN.md)

**Out of the box.** The device includes a Mandarin welcome, a sample message, starter reading audio and lab prompts. Studio includes the matching character and phrase library. Playback needs no model, cloud account, microphone or API key.

**Choose a voice for replies.** Studio turns new replies into speech with local eSpeak NG by default. Changing the engine leaves the device's built-in prompts alone. Configure recognition, chat and speech synthesis separately. Local synthesis alone does not keep the entire conversation on your network.

| BABYBOX_VOICE | Requirements | Voice and data |
| --- | --- | --- |
| `espeak` (default) | Install `espeak-ng` and FFmpeg on Studio's PATH | Local Mandarin with no model files. Lightweight, with a somewhat mechanical voice. |
| `piper` | Mandarin model and Python dependencies below | Local neural synthesis. Studio loads the model on the first request and reuses it. There is no automatic model download. |
| `doubao` | Bring your own credentials and a voice you have permission to use. Follow the service terms. | Selecting this option sends the text to the cloud for synthesis. Charges may apply. |

Set `BABYBOX_VOICE_PRESET` to `gentle` (default), `bright` or `calm`. eSpeak NG varies voice, pitch and speed. Piper Chaowen has a single speaker, so these presets adjust speaking rate. Doubao uses the voice configured for your account.

After changing environment variables, recreate the Studio container or restart the local service. Invalid settings and engine failures return errors without switching to a paid provider. Keep replies brief. Dynamic speech accepts up to 120 characters and the device supports up to 20 seconds of audio per reply.

## Select a voice in the launcher

From the BabyBox root, run `python3 babybox.py --preset bright` for the bright eSpeak NG preset. Run `python3 babybox.py --offline-voice --preset gentle` for local neural speech synthesis and recognition. Both commands start Studio. Spoken replies also need a configured device and conversation service. For home deployments, keep `--lan` and the host address in your command. The launcher uses command-line options. Use the environment variables above when deploying Studio directly.

## Install local models

Run these commands from the BabyBox repository root. Replace the example private directory `build-local/private` with the host directory that Studio mounts read-only. If the directory is missing, the script creates it for the current user with mode 0700. Give the Studio service user the read access it needs without broadening access to directories that contain secrets.

```sh
python3 tools/models.py --dir build-local/private --asr --piper
```

`--asr` installs the Mandarin [Vosk small-cn 0.22](https://alphacephei.com/vosk/models) model (Apache-2.0) in `vosk-model/`. Omit this option if you only need speech synthesis. Omit `--piper` for the default eSpeak NG engine. The script installs data files only. Install the corresponding engine dependencies in the runtime separately.

The installer checks pinned SHA-256 digests, reuses matching files and stops on conflicts without overwriting existing files. Downloads contact only the model distributors and upload no text or recordings. Studio does not run the download tool during normal operation.

For a host without internet access, collect `vosk-model-small-cn-0.22.zip`, `zh_CN-chaowen-medium.onnx` and `zh_CN-chaowen-medium.onnx.json` on another computer. Put them in a single cache directory. The installer reads the cache without modifying it. `--offline` disables network access even if a file is missing. Omit `--cache` if all required models are already installed.

```sh
python3 tools/models.py --dir build-local/private --cache build-local/cache --offline --asr --piper
```

## Run Piper on your home network

Get the [Piper Chaowen Mandarin medium model](https://huggingface.co/rhasspy/piper-voices/tree/main/zh/zh_CN/chaowen/medium) and its metadata. Store `zh_CN-chaowen-medium.onnx` and `zh_CN-chaowen-medium.onnx.json` as `voice.onnx` and `voice.onnx.json` in Studio's read-only private mount. The example uses the default container path. You can use another absolute path. The configuration filename always appends `.json` to the model path.

```dotenv
BABYBOX_VOICE=piper
BABYBOX_VOICE_PRESET=gentle
BABYBOX_PIPER_MODEL=/run/xiaote/voice.onnx
```

Studio needs FFmpeg, NumPy, ONNX Runtime and pypinyin. Install the additional Python dependencies in a dedicated virtual environment or a custom image.

```sh
python3 -m pip install numpy onnxruntime pypinyin==0.55.0
```

With the variables above set in Studio's runtime, run this check from `tools/studio`. You can do this without a device. The output includes the audio size in bytes. Audio is mono 16 kHz signed 16-bit little-endian PCM at 32,000 bytes per second.

```sh
python3 -c "import tts; print(tts.provider(), len(tts.synthesize('小球滚下去啦。')))"
```

Studio uses Mandarin pinyin and tones. It handles Chinese text, digits and common punctuation. It may skip some foreign text, symbols or rare characters and may pick the wrong reading for a character with multiple pronunciations. For pronunciation practice, use the course's reviewed reading index.

## Rebuild device audio offline

**For maintainers.** A normal installation uses the bundled audio. Install FFmpeg, NumPy, SciPy, Requests and ONNX Runtime on the build host. Run the following commands from the BabyBox repository root.

If you installed models as described above, point the generator directly to the private directory. No copying or renaming is necessary. The launcher defaults to `~/.babybox/lan/private` for home deployments and `~/.babybox/demo/private` for local demos. For the initial online setup, run `python3 tools/models.py --dir build-local/private --piper`. An older build cache containing `chaowen.onnx` and `model.json` also works.

```sh
python3 tools/offline_voice.py --model-dir build-local/private
```

The generator writes temporary audio, then checks formats, device partition limits, the reading index and starter pack consistency before placing the output in `build-local/offline-voice/`. It never calls a paid service. The full course takes longer on slower CPUs. Model randomness may produce small byte differences. If the generator cannot reliably trim a syllable, it stops. Check the word's pronunciation instead of substituting silence.

To update tracked assets, run these commands on a clean branch. The generator rebuilds and verifies the audio before replacing files. Listen to the actual output and inspect the diff before committing. Release matching updates to the device app and Studio.

```sh
python3 tools/offline_voice.py --model-dir build-local/private --apply
python3 tools/offline_voice.py --verify
python3 -m unittest discover tools -p 'test_offline_voice.py'
(cd tools/studio && python3 -m unittest test_lessons test_tts)
sh tests/run_lab_audio.sh
sh tests/run_reading.sh
```

`--verify` checks audio fingerprints against the [asset manifest](offline_voice.json), flags extra files, checks the public lab pack and compares the nine built-in characters with Studio's recordings. Commit the manifest with the assets. It helps catch accidental edits and local files. Review changes to the manifest itself and the build artifacts before release.

## Sources and reproducibility

- `media/prompts/*.mp3` and `media/voices/star.mp3` come from the [local pinyin script](offline_voice.py) and Piper Chaowen. A short synthesized tone ends the recording prompt.
- `media/music/train.mp3` contains nine seconds of wheel, rail and steam sounds generated from seeded noise by [train.effects()](library/train.py).
- `media/lab.bin` contains 13 local prompts. The seventh uses the bell impact generated by [ding()](lab/make_audio.py). Public builds use LA01 only. Keep local LA02 extensions and personal forms of address out of public builds.
- `media/reading.bin` contains nine starter characters and 13 interactive prompts. Studio's `studio/lesson_assets/voice.zip` contains 1,685 clips indexed by pinyin and tone for 3,635 characters and phrases. The initial release reused 1,684 matching clips from an earlier local Piper bank, regenerated `cang2` from 捉迷藏 and removed unused readings. The optional `--reuse-bank` argument only accepts an older Piper bank with the fingerprint specified in the manifest. A full rebuild needs no older files.
- The generator checks the model and configuration SHA-256 digests in [offline_voice.json](offline_voice.json). The model repository lists MIT. The [OHF voice dataset](https://github.com/OHF-Voice/voice-datasets) lists CC0. Thanks to its contributors for the Mandarin speech data. This repository excludes model weights, original training data and private voice caches. Individual assets and third-party software retain their respective licenses.
- [eSpeak NG command reference](https://github.com/espeak-ng/espeak-ng/blob/master/src/espeak-ng.1.ronn) · [Course sources and glyph licenses](studio/LESSONS.md) · [Lab audio format](lab/README.md) · [Reading assets and tests](reading/README.md)

## Private prompts

To prepare a private Doubao welcome and sample messages, run `python3 tools/studio/prompts.py` to inventory the local cache only. Once you have credentials and permission to use the voice, explicitly add `--synthesize --max-new 13` to authorize synthesis of up to 13 missing prompts. This may incur charges. The tool stages files only in `build-local/doubao-prompts/` and leaves the official device assets intact. Never commit personal caches or output from private voices.

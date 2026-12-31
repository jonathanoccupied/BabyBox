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

## Preview and choose a voice

In Docker Studio open **使用指南 → 试听小特的回答**. Choose a preset, a test phrase and **试听**. Try the duck sentence, numbers, a question or characters with multiple pronunciations. No device is needed. These selections change dynamic replies only. Python `--local` and Studio Lite have no speech services.

| Try | From the project root | Outcome |
| --- | --- | --- |
| Lightweight synthesis | `python3 babybox.py` | eSpeak NG. Recognition and chat default to off |
| Neural speech only | `python3 babybox.py --voice piper` | Download or verify Chaowen |
| Local recognition and lightweight speech | `python3 babybox.py --asr vosk --voice espeak` | Test Mandarin recognition with a bundled sample |
| Both local models | `python3 babybox.py --offline-voice` | Vosk and Piper. [Configure chat separately](studio/PROVIDERS.md) |

These examples assume no provider environment variables are set. At home, retain your original `--lan` and address when recreating the container. Use either the `--offline-voice` shortcut or individual flags. The latter override `BABYBOX_ASR` and `BABYBOX_VOICE`. Failures do not trigger a paid fallback.

**Save a choice.** Select **使用此预设** to test and save it in the Studio media volume. It applies on the next reply and survives restarts with the same volume. Engines have separate choices. Previews leave your settings intact. Priority from highest to lowest is `--preset`, `BABYBOX_VOICE_PRESET`, the saved choice and the gentle default. For example, `python3 babybox.py --preset bright` locks the bright preset. Other presets are still available for preview. Remove both locks and recreate the container to restore the saved choice. Refresh with **重新读取** if two tabs disagree.

**Check readiness.** Click **检查本地服务** for separate recognition, chat and synthesis results. Disabled and skipped services have no passing result. See the [provider checks](studio/PROVIDERS.md) for privacy and troubleshooting. Timings measure the Studio test only. Verify microphone and speaker performance on the physical device.

**Limits.** Device requests to `/speak` accept up to 60 characters and at most 256 UTF-8 bytes. The standalone synthesis function accepts 120 characters. Audio is limited to 20 seconds in both cases. Both local engines convert numbers into Mandarin words before synthesis. Four or more digits are read individually. Check actual pronunciation before using generated audio in a lesson.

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

## Optional local speakers

The default Piper download has one speaker, Chaowen. The three presets change its speed. You can add trusted, licensed Mandarin models with one or more speakers. Studio never downloads additional voices. Verify provenance, usage rights and model safety independently. Checksums only detect changed files.

1. In your private directory (`~/.babybox/demo/private` or `~/.babybox/lan/private` by default), create `voices/`. Put `spring.onnx`, `spring.onnx.json` and `manifest.json` together in it. Use ordinary files, with read access for Studio. Keep these files private.
2. Replace both placeholders below with the approved files’ lowercase SHA-256 digests (64 characters each). Use speaker IDs from the actual model. For a single speaker, keep only ID 0. Give each speaker a distinct short display name.
3. Recreate the container with `BABYBOX_EXTRA_VOICES=1 python3 babybox.py --voice piper`, retaining any other flags you use. In Studio, preview the speaker and speed separately. Remove `--preset` and `BABYBOX_VOICE_PRESET` before saving a choice. A preset lock always uses Chaowen.
4. After editing files, recreate Studio and check again. An invalid manifest, file or checksum disables the extra list. If a saved speaker disappears, choose and save another speaker before using dynamic replies.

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

**Compatibility.** Up to six models and 12 listed speakers per model. Model IDs must match `[a-z][a-z0-9_]{0,15}` and the filename stem. Single-file ONNX up to 96,000,000 bytes, JSON metadata up to 64 KiB, manifest up to 16 KiB. Requires `zh_CN`, `pinyin`, Chaowen-compatible syllable and tone IDs, one integer per phoneme, and 16, 22.05 or 24 kHz audio. Use the standard Piper inputs `input`, `input_lengths`, `scales`, plus an int64 vector `sid` for multi-speaker models. The output must be a single float waveform. Studio verifies the graph at first use. Listing a speaker does not establish that its model can synthesize or that pronunciation is correct.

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

- [Recognition sample](studio/album-sample.wav) is a local Piper Chaowen rendition of 打开相册 using the gentle preset, stored as mono 16 kHz 16-bit WAV. To reproduce, wrap the PCM from `tts.synthesize('打开相册', preset='gentle')` with a WAV header using the verified local Piper model. Output can vary. Verify the replacement against a real Vosk model before updating the digest in [voice_lab.py](studio/voice_lab.py).
- `media/prompts/*.mp3` and `media/voices/star.mp3` come from the [local pinyin script](offline_voice.py) and Piper Chaowen. A short synthesized tone ends the recording prompt.
- `media/music/train.mp3` contains nine seconds of wheel, rail and steam sounds generated from seeded noise by [train.effects()](library/train.py).
- `media/lab.bin` contains 13 local prompts. The seventh uses the bell impact generated by [ding()](lab/make_audio.py). Public builds use LA01 only. Keep local LA02 extensions and personal forms of address out of public builds.
- This development build includes `media/explore.bin` with 12 more characters and `media/hints.bin` with [41 advanced prompts](lab/hints.py). The paper boat plays [13 fixed lines](lab/story_lines.py) from `media/story.bin` on Mosaico. Studio voice settings do not change them. The local Piper recording of 打开相册 in `studio/album-sample.wav` has a separate digest in `studio/voice_lab.py`.
- `media/reading.bin` contains nine starter characters and 13 interactive prompts. Studio's `studio/lesson_assets/voice.zip` contains 1,685 clips indexed by pinyin and tone for 3,635 characters and phrases. The initial release reused 1,684 matching clips from an earlier local Piper bank, regenerated `cang2` from 捉迷藏 and removed unused readings. The optional `--reuse-bank` argument only accepts an older Piper bank with the fingerprint specified in the manifest. A full rebuild needs no older files.
- The generator checks the model and configuration SHA-256 digests in [offline_voice.json](offline_voice.json). The model repository lists MIT. The [OHF voice dataset](https://github.com/OHF-Voice/voice-datasets) lists CC0. Thanks to its contributors for the Mandarin speech data. This repository excludes model weights, original training data and private voice caches. Individual assets and third-party software retain their respective licenses.
- [eSpeak NG command reference](https://github.com/espeak-ng/espeak-ng/blob/master/src/espeak-ng.1.ronn) · [Course sources and glyph licenses](studio/LESSONS.md) · [Lab audio format](lab/README.md) · [Reading assets and tests](reading/README.md)

## Private prompts

To prepare a private Doubao welcome and sample messages, run `python3 tools/studio/prompts.py` to inventory the local cache only. Once you have credentials and permission to use the voice, explicitly add `--synthesize --max-new 13` to authorize synthesis of up to 13 missing prompts. This may incur charges. The tool stages files only in `build-local/doubao-prompts/` and leaves the official device assets intact. Never commit personal caches or output from private voices.

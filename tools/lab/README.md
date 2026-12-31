# BabyBox · Offline lab audio

**English** · [简体中文](README.zh-CN.md)

On Mosaico the paper boat uses `media/story.bin`. Its `ST01` header precedes [13 individual clips](story_lines.py) in the same format as the advanced hints, with a 196,000-byte cap for the entire bank. A failed cue stops the previous line and keeps both picture choices available. Run `python3 tools/test_story_audio.py` from the root to check the captions, order and pack. On macOS run `sh tests/run_story.sh` and `sh tests/run_lab_audio.sh` for branching, drawing and decoding.

This development build adds `media/hints.bin`. Each set of three advanced levels shares one short hint. Tap the bulb for text and speech. Missing or invalid audio leaves the text available. After `LH01` come 41 independent IMA ADPCM clips with the `LA01` parameters below. Each clip ends with a little-endian CRC32 over its length field and audio. Budget 410,000 bytes. Run `python3 tools/test_hints.py` to check the [scripts and order](hints.py).

`media/lab.bin` contains 13 Mandarin prompts. Both the lab and the welcome message use [local Piper Mandarin](../VOICES.md). Playback requires no network connection or recording. The firmware ships with the audio. Include the library partition when installing on a new device. The seventh prompt starts with a locally synthesized bell.

## Verify or regenerate the audio

Use the [offline generator](../VOICES.md#rebuild-device-audio-offline) for public updates. It rebuilds the prompts shared across the five themes, the reading pack and the startup sounds.

Run these commands from `projects/babybox`. The speech script tests require NumPy, SciPy and requests. These commands use mock services and the bundled files only. The listening sample goes through the same C decoder as the device.

```sh
python3 -m unittest discover tools/lab
sh tests/run_lab_audio.sh build-tests/lab-audio/cues.pcm
sh tests/run_lab_audio.sh --hints build-tests/lab-audio/hints.pcm
ffmpeg -f s16le -ar 16000 -ac 1 -i build-tests/lab-audio/hints.pcm build-tests/lab-audio/hints.wav
ffmpeg -f s16le -ar 16000 -ac 1 -i build-tests/lab-audio/cues.pcm build-tests/lab-audio/cues.wav
```

### Doubao tools for private builds only

**These tools overwrite the local lab audio file.** Keep private voice output out of public builds. Match the order of `CUES` to `components/app_hello/lab/audio.h`. The Git-ignored `build-local/lab-speech/` directory caches recordings by voice and text. Run `python3 tools/lab/make_audio.py` to repack from the cache only. Missing files stop the process without triggering network requests.

Confirm the scope of any paid Doubao requests first. Set `DOUBAO_SPEECH_KEY` and an authorized `BABYBOX_DOUBAO_SPEAKER` for the current process. Run `python3 tools/lab/make_audio.py --synthesize` to generate only the missing fixed prompts. You can resume after a failure. The script replaces the output only when all prompts pass. Never commit credentials, device configuration or raw voice caches.

The script applies a low-pass filter and downsamples mono 16 kHz PCM to 8 kHz. It preserves a margin around the speech and pauses within each sentence, normalizes loudness and limits peaks. Check each recording by ear and run the tests above to verify pronunciation, volume and the bell before rebuilding the system update.

## Personalized prompts for one device

Put three short lines in the local file `build-local/lab-lines.txt` in this order — opening, bell ringing, seesaw balanced. Limit each line to 24 characters. Run `python3 tools/lab/make_audio.py --personal` to generate `build-local/lab-extra.bin` from the local cache. Missing files or cache entries stop the process by default. Cache-only builds work offline.

Only add `--synthesize` after approval for the cost of those specific lines. Using `--synthesize` sends the personalized wording and other text to the cloud and incurs charges. Avoid children's real names and other personal information. Do not publish these lines, the recordings or the personalized firmware.

When the device build detects the extension, it generates `LA02` in the library with three extra clips in the standard prompt format. The opening and success prompts each rotate through their variants. Tapping the speaker again repeats the last sound. Remove the extension and repack to return to the public version. The simulator plays only the standard prompts by default. Never publish a personalized library or system update as a public release.

## File format

The `LA01` header precedes 13 separate mono 8 kHz IMA ADPCM clips. Each clip starts with an unsigned little-endian 16-bit count of the following bytes. Read each byte's low nibble first, then its high nibble. The initial predictor and step index are both zero for each clip. The decoder expands only the requested prompt, converts samples to G.711 μ-law and sends them to the playback queue through the reading audio interface.

The public audio budget is 99,000 bytes, with a four-second maximum per clip. When extending the content, keep the enum and resource order in sync and recheck free space in the application and media partitions.

## Home screen and simulator

Use librsvg's `rsvg-convert tools/lab/flask.svg -o components/app_hello/ui/art/lab.png` to rebuild the home screen icon. Native C draws the remaining screens. See the [build guide](../../docs/BUILD.md) to start the simulator. From its home screen, run `python3 tests/lab_touch.py --url http://127.0.0.1:3222/` using the actual port printed at startup. The script sends touch events through the browser to the native simulator. It checks all five themes, the cross-theme adventure, level selection, dragging, retry, back navigation and swiping right from home. Screenshots go to `build-tests/lab-frames/`.

Each group resumes at its first unfinished level. Yellow retries and green changes levels. Tap the title at the top to pick a level. In advanced activities, tap the light bulb for a hint. Success plays just the first 440 ms of the shared bell.

To test hardware inputs in the simulator, set `BABYBOX_SIM_INPUT` before launch to the absolute path of a local test file that does not yet exist. Pass the same path to `tests/lab_touch.py` as `--control`. The first column is the AI button sequence number. Each change simulates one press. The second column is left-right tilt from -100 to 100. You can append front-back tilt, rotation, relative heading and a nudge sequence number on the same line. Each additional axis ranges from -100 to 100. A change to the nudge sequence triggers a single frame. The simulator never restarts the device or changes the network.

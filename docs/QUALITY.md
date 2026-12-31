# BabyBox 2.1.0-dev · Family validation

**English** · [简体中文](QUALITY.zh-CN.md) · [Home](../README.md) · [Activities](LEARN.md) · [Privacy](PRIVACY.md)

**Unreleased development work.** The USB wizard is pinned to v2.0.0. Hardware recovery, pairing and family trials still need validation. Try the local browser file first.

## Choose one activity

| Goal | Start | Look for |
| --- | --- | --- |
| Play together | Open `BabyBox-Lite.html` or [build a copy](CLOUDFLARE.md) | One ring and one quiet attempt, then take turns. No account or microphone required |
| Listen to Xiaote | [Docker Studio](INSTALL.md) starts with eSpeak NG. Use `--offline-voice` for Vosk and Piper | Preview a phrase in 使用指南, save a preset, restart and verify it. Run 检查本地服务 to test each stage |
| Try the released box | Back up the device and use the [v2.0.0 instructions](DEVICE.md) | The bear, the first nine character cards and the flask |
| Try new device content | Use this Git revision and the [build steps](BUILD.md) for a simulator and a full bundle | Tap the red ball for five toys. The flask still opens the original lab. Two offline packs contain 9 and 12 characters |
| Connect a household | Build paired firmware for a trusted LAN | Sync a test picture first. Authorize message backup and transcription separately. Clear personal data before transfer |

<img src="assets/family-play.png" width="27%" alt="Ball challenge in a mobile browser"> <img src="assets/paper-boat.png" width="27%" alt="One possible story ending"> <img src="assets/family-night.png" width="40%" alt="Quiet goal on the device simulator">

## Five minutes at home

Let your child try ringing the bell before showing how. Reverse the goal. Ask where the ball might stop before your turn, and try playing on mute. Switch to 接故事 and take turns picking pictures. Choose another ending together. Look for 鱼 and 山 under 识字计划. Switch between the sprout and star profiles to check separate marks. Exported marks exclude puzzle cards and media. Profiles provide no access control. Guest marks disappear when switching or reloading. Two days later, try finding a character or demonstrating the discovery somewhere new. Allow stopping at any time. Keep names, photos, recordings and schedules out of notes.

## Local checks and open questions

- **Browser.** Nine Node tests, two site tests and three standalone file tests passed. Offline Chrome exercised touch, alternate endings and 3,635 cards. The ball uses 121 paths from the C solver. Cross-tab edits, conflicts, import preview and undo were tested. Mobile hardware, other browsers and voluntary replay remain open.
- **Device.** ESP32-S31 with ESP-IDF 6.2 built a full bundle. Host tests cover 1,452 slope cases, all ten goals, passing a challenge and intermediate redraws. The native simulator starts and responds. Reading and audio decoder line coverage measured 95.64% and 100%. Physical USB, frame times, buttons, audio, standby and power recovery remain open.
- **Content.** The C decoder processed all 41 advanced hints with length, level and truncation checks. The second pack is optional and a valid paired course takes priority. Independent listening and teaching review and long-term retention remain open.
- **Studio.** Of 253 tests, 251 passed. Two need an optional legacy intent model and were skipped. Seven selected configuration, voice and consent modules measured 93% aggregate line coverage. Backup can be stopped even when voice settings fail. Item deletion, safe transfer, at-rest protection and household isolation remain open.
- **Speech.** ARM64 Docker and emulated Linux/amd64 recognized the fixed 打开相册 sample without executing an album command. Single checks took 483 and 904 ms respectively. Use these times only as evidence of a working connection. Piper Chaowen used three speeds. eSpeak NG used three variants. Both rendered four phrases per setting. Presets survived restart on both architectures. Extra speakers used a synthetic test model. [Configured chat options](../tools/studio/PROVIDERS.md) include Ollama, DeepSeek, OpenAI, Qwen and compatible endpoints. Live chat, cloud billing, children's speech and additional licensed speakers have not been validated.
- **Installation.** The v2.0.0 digest and partition metadata were checked with 11 simulated tests and a macOS Tk cancellation walkthrough. The four packaging, verification and wizard modules measured 91% aggregate line coverage. Passive USB discovery recognized control and data ports. Live identity, physical update, Windows and interrupted installation recovery remain open.

The application uses 4,542,640 of 4,653,056 bytes and the library uses 3,431,342 of 3,670,016. The table, application, model, UI and library matched the bundle manifest. No messages partition was included. Keep the application and resources together. The final build wrapper recorded two warnings. The SDK skipped an untrusted component extension and its size check flagged the smaller recovery partition `vibe_mode`. The application targets `main_app`. The simulator decodes images beyond its startup cache lazily. Measure on hardware.

Before a family release, prove physical recovery, per-request USB origin and approval, safe transfer and cancellation with synthetic data. Run formative trials with consent before freezing a version. Then test the same build with two independent groups of 20 households over eight days and 25 tasks per household. Require each round to exceed 9.50 overall, reach 9.00 in each dimension and clear privacy and safety requirements. **No family score has been measured.**

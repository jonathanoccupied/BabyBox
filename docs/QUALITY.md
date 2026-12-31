# BabyBox 2.1.0-dev · Family validation

**English** · [简体中文](QUALITY.zh-CN.md) · [Home](../README.md) · [Activities](LEARN.md) · [Privacy](PRIVACY.md)

**Unreleased development work.** The USB wizard is pinned to v2.0.0. Hardware recovery, pairing and family trials still need validation. Children play directly on Mosaico. Studio and Studio Lite help parents manage, prepare and preview activities.

## Start on the device

<img src="assets/device-story-home.png" width="32%" alt="Story entrance below the bear"> <img src="assets/device-story-fog.png" width="32%" alt="A bell and firefly in the fog"> <img src="assets/device-story-ending.png" width="32%" alt="The duck follows a reflection home">

These 480 × 480 native simulator captures use the firmware’s C drawing and input code. Physical display and touch still need testing.

| Goal | Start | Look for |
| --- | --- | --- |
| Tell a story | Use the [full development build or simulator](BUILD.md) and tap the paper boat below the bear | Listen and pick a picture. Repeat, go back, switch endings and return home |
| Experiment on Mosaico | Tap the red ball above the bear or the flask on the left | The ball opens five toys, the flask the original lab. The book alternates packs of 9 and 12 characters |
| Try the released box | Back up the device and use the [v2.0.0 instructions](DEVICE.md) | The bear, the first nine character cards and the flask. No paper boat story |
| Preview as a parent | Open `BabyBox-Lite.html` or [build a copy](CLOUDFLARE.md) | Try the ball and story in a browser. Marks and media stay in the browser |
| Listen to Xiaote | [Docker Studio](INSTALL.md) starts with eSpeak NG. Use `--offline-voice` for Vosk and Piper | Preview a phrase in 使用指南, save a preset, restart and check it. Fixed story lines are independent |
| Connect a household | Build paired firmware for a trusted LAN | Sync a test picture first. Authorize message backup and transcription separately. Clear personal data before transfer |

## Five minutes at home

Let your child try ringing the bell before showing how. Reverse the goal. Ask where the ball might stop before your turn, and try playing on mute. Go home, tap the boat and take turns picking pictures. Choose another ending together. Parents can separately look for 鱼 and 山 under 识字计划 in Studio Lite. Switch between the sprout and star profiles to check separate marks. Exported marks exclude puzzle cards and media. Profiles provide no access control. Guest marks disappear when switching or reloading. Two days later, try finding a character or demonstrating the discovery somewhere new. Allow stopping at any time. Keep names, photos, recordings and schedules out of notes.

## Local checks and open questions

- **Device story.** Host tests passed for 16 paths, 31 visual states, four endings and 13 lines. The story state machine, drawing and view each reached 100% line coverage. All 16 routes ran on the native simulator with caption and voice length checks, replay, back, alternate endings, restart and exit. Hardware sound, touch and discovery by children remain open.
- **Browser.** Nine Node tests, two site tests and three standalone file tests passed. Offline Chrome exercised touch, alternate endings and 3,635 cards. The ball uses 121 paths from the C solver. Cross-tab edits, conflicts, import preview and undo were tested. Mobile hardware, other browsers and voluntary replay remain open.
- **Device.** ESP32-S31 with ESP-IDF 6.2 built a full bundle. Host tests cover 1,452 slope cases, all ten goals, passing a challenge and intermediate redraws. The native simulator starts and responds. Reading and audio decoder line coverage measured 95.64% and 100%. Physical USB, frame times, buttons, audio, standby and power recovery remain open.
- **Content.** The C decoder processed all 41 advanced hints with length, level and truncation checks. The second pack is optional and a valid paired course takes priority. Independent listening and teaching review and long-term retention remain open.
- **Studio.** Of 253 tests, 251 passed. Two need an optional legacy intent model and were skipped. Seven selected configuration, voice and consent modules measured 93% aggregate line coverage. Backup can be stopped even when voice settings fail. Item deletion, safe transfer, at-rest protection and household isolation remain open.
- **Speech.** ARM64 Docker and emulated Linux/amd64 recognized the fixed 打开相册 sample without executing an album command. Single checks took 483 and 904 ms respectively. Use these times only as evidence of a working connection. Piper Chaowen used three speeds. eSpeak NG used three variants. Both rendered four phrases per setting. Presets survived restart on both architectures. Extra speakers used a synthetic test model. [Configured chat options](../tools/studio/PROVIDERS.md) include Ollama, DeepSeek, OpenAI, Qwen and compatible endpoints. Live chat, cloud billing, children's speech and additional licensed speakers have not been validated.
- **Installation.** The v2.0.0 digest and partition metadata were checked with 11 simulated tests and a macOS Tk cancellation walkthrough. The four packaging, verification and wizard modules measured 91% aggregate line coverage. Passive USB discovery recognized control and data ports. Live identity, physical update, Windows and interrupted installation recovery remain open.

The application uses 4,552,368 of 4,653,056 bytes and the library uses 3,597,138 of 3,670,016. The table, application, model, UI and library matched the bundle manifest. No messages partition was included. Keep the application and resources together. The final build wrapper recorded two warnings. The SDK skipped an untrusted component extension and its size check flagged the smaller recovery partition `vibe_mode`. The application targets `main_app`. The simulator decodes images beyond its startup cache lazily. Measure on hardware.

Before a family release, prove physical recovery, per-request USB origin and approval, safe transfer and cancellation with synthetic data. Run formative trials with consent before freezing a version. Then test the same build with two independent groups of 20 households over eight days and 25 tasks per household. Require each round to exceed 9.50 overall, reach 9.00 in each dimension and clear privacy and safety requirements. **No family score has been measured.**

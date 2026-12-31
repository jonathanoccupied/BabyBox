# What can BabyBox do?

**English** · [简体中文](FEATURES.zh-CN.md)

[Home](../README.md) · [Install Studio](INSTALL.md) · [Pair a box](BUILD.md) · [Activities](LEARN.md) · [Privacy](PRIVACY.md)

A child can start with a picture card, change a ramp until a ball rings a bell, and record an explanation for someone else to hear. Parents choose what goes on the box. The setups below show where each feature runs.

**Development build.** On Mosaico, tap the paper boat below the bear for a narrated story with four endings or the red ball above the bear for five toys. Parents can preview the ball challenge and story in `BabyBox-Lite.html`. Offline reading rotates between packs of 9 and 12 characters. Advanced experiments have 41 new spoken hints. Studio has [voice checks and previews](../tools/studio/PROVIDERS.md). [Version differences](QUALITY.md)

| Setup | What you can try | What you need |
| --- | --- | --- |
| Standalone v2.0.0 box | Nine starter characters, 135 experiments, local recording and playback and fixed Mandarin commands | ESP-Mosaico and the [generic system update](https://github.com/jonathanoccupied/BabyBox/releases/latest) |
| Studio demo | Browse the course and try importing media, even without a board | Python 3.10+, Docker with Compose v2.20+ and `python3 babybox.py` |
| Native demo | Edit media and preview the course on one Mac or Linux machine | [Local Python without Docker](INSTALL.md) |
| Studio Lite | Mark and print reading cards or organize browser-local files | [Deploy to Cloudflare](CLOUDFLARE.md) |
| Paired home setup | Family video, music, photos, two-way messages, lesson sync and reading reports | Studio on a trusted LAN, a private build with its connection details, Wi-Fi and [USB pairing](BUILD.md) |
| Voice assistant | Short questions and follow-ups, media search, playback, volume and preferences | A paired setup, speech recognition, a model that supports tool calls and speech synthesis |

The device and Studio display Simplified Chinese. The lessons, speech recognition and example requests use Mandarin. The screenshots below come from the native simulator and a Studio library with synthetic data.

## On the device

<img src="assets/device.png" width="31%" alt="The bear and four home buttons"> <img src="assets/reading.png" width="31%" alt="Choose 山 or 鱼 after hearing the word for fish"> <img src="assets/lab.png" width="31%" alt="Choose a science experiment">

### Talk to the bear

Tap Xiaote, the bear on the home screen. With firmware built from `main`, you can also say **小特小特** (*Xiǎotè Xiǎotè*) or **你好小特** (*Nǐ hǎo Xiǎotè*) in Mandarin. Both phrases work only on the home screen. The device checks them locally without saving or uploading the wake audio. Wait for Xiaote to greet you before speaking. Use one short request at a time. The standalone box recognizes a fixed set of phrases. Natural language and general questions require the configured assistant.

| Try saying | What it means | What happens |
| --- | --- | --- |
| 听歌 | Play music | A standalone command. A fresh box can play the sample train sound. Add your own songs through Studio. |
| 我要留言 | I want to leave a message | Opens the recorder. Tap the microphone to begin. |
| 打开相册 | Open the photo album | The assistant opens the image list. It can also open videos, music, messages or home. |
| 我想听儿歌 | Play a children’s song | The assistant looks for matching music in your enabled library. |
| 播放小火车的视频 | Play a video about a little train | The assistant searches enabled family videos. Upload and name a matching clip first. |
| 把音量调到30 | Set the volume to 30 | The assistant can check device status and set volume from 1 to 85. |
| 为什么木头会浮起来？ → 那铁船呢？ | Why does wood float? What about a steel ship? | Ask a question and follow up in the same session. Check answers together. |
| 记住我最喜欢蓝色 → 我喜欢什么颜色？ → 忘记我喜欢的颜色 | Remember, recall and forget a favorite color | These are three separate requests. A preference can be updated or deleted on request. |

**Two kinds of memory.** Studio can reuse up to three recent exchanges during the same device session for 90 seconds after a turn. The 90-second limit controls reuse. It does not guarantee deletion. On an explicit request the assistant can store one preference each for color, animal, food, music and interest in Studio. All users of that box share those five slots. Changing preferences clears the recent conversation context. Avoid identifying details. Cloud models can receive relevant tool results, including media names and preferences.

### Watch, listen and leave messages

- **Video and photos.** Tap the TV. Swipe sideways between video, music, photos and messages, and vertically to change pages. Tap a thumbnail in the four-tile grid. Swipe up or down in full screen to switch items. Tap the center of a video to pause or resume. Tap elsewhere for the back arrow. Swipe right from the left edge of a list to go home.
- **Music and stories.** Tap the headphones. A tap on a row plays, pauses or resumes it. Music advances through the list and can keep playing at home or over photos. During the current boot the box remembers up to 16 interrupted songs if their media versions still match. A message plays once.
- **Recordings.** Tap the microphone on the home screen and then the large microphone to start. Tap to finish or let the box stop after speech ends, up to 20 seconds. Listen back immediately. Swipe left from home to find the newest recordings first, with durations and waveforms. Local recordings are unencrypted. In this build a parent must opt in under 使用指南 → 盒子里的留言 to back up existing and future recordings. Older builds may upload automatically. [Privacy details](PRIVACY.md)
- **Content.** The public package has no family video, photo collection or song catalog. A paired box can stream media and play available cached copies offline. Large items may only stream. A successful sync updates the catalog of up to 256 enabled items.

### Learn to read and experiment

Tap the **book**. Listen to the word, choose between two characters, try again if necessary and watch the stroke order. Tap the completed character to replay the strokes. The first nine are 鱼、山、小、兔、猫、水、日、月、鸟. There are three questions per round. Studio sends further practice from a course of 3,000 characters and 635 words and phrases. The exercise checks recognition. It does not grade handwriting or pronunciation.

Tap the **flask** or swipe right from home. Try touch controls in every level or tilt the board where supported. Tap the light bulb for a hint, yellow to retry or green to move on. Skipping a level does not mark it complete. Lab progress stays on the device. Use touch to enter reading and the lab.

<img src="assets/ramp.png" width="31%" alt="A ball on a ramp facing a bell"> <img src="assets/pond.png" width="31%" alt="Compare a floating duck with a sinking rock"> <img src="assets/circuits.png" width="31%" alt="Close a circuit to turn on the lamp">

| Lab | Levels | A question to investigate |
| --- | ---: | --- |
| Ball | 30 | Will the ball reach the bell if you move its starting point? |
| Water | 30 | Which objects float? How does adding cargo change the boat? |
| Balance | 30 | Can you balance the lever by moving only the pivot? |
| Light | 30 | What happens to a shadow when the light moves? |
| Engineering | 15 | Which switches need to close before the lamp lights? |

Press the **orange AI button** for volume, brightness, screen timeout and the system Wi-Fi setup. Start a conversation from the bear. [Try a family activity](LEARN.md).

### Saving battery power in source builds

Tap **自动息屏** to cycle through 30 seconds, 1 minute, 3 minutes and off. A fresh installation uses 1 minute. An upgrade keeps your saved choice. The first touch wakes the display without opening an app. Tap again to select something.

With the battery discharging, the box powers off after about 10 more idle minutes with the display dark. Press the power button to start it again. Music can play with the screen dark. Playback, voice commands, recording and charging prevent automatic shutdown. Pending writes delay shutdown until the data is safe. Choosing **关闭** disables both timers.

## In BabyBox Studio

![Studio showing example media and the controls parents use to preview and publish them](assets/studio.png)

1. **Build a library.** Drag several files into **素材库** (library). Studio prepares formats for the device. Edit titles, descriptions and aliases, then search by the words your child actually uses.
2. **Make shorter clips.** Preview a video, select a time range and save it as a new clip while keeping the original. Listen to audio or compare an original picture with the square crop shown on the device.
3. **Choose what is available.** Filter by playback status and pause or enable individual items. The box picks up changes on its next successful sync. Pausing an item leaves originals and backups intact.
4. **Send a voice note.** Use **录段语音** to record up to 60 seconds in a supported browser. Preview it before uploading. Recordings copied from the box start with playback disabled in Studio. Review them before making them available. Automatic transcription is a separate opt-in.
5. **Follow reading progress.** Open **识字进度**. Browse stages and characters before pairing. With synced answers, inspect first attempts and hints over the last seven days, individual characters, phrases and review dates. A correct first answer after a preview differs from recalling a character days later. [See a sample report](assets/progress.png).
6. **Check services.** Open **使用指南** to see pairing, recognition, the conversation model and speech output. Configure keys and providers on the host. The dashboard only reports those settings.

### A first project to try together

Film a paper boat in a bowl. Keep identifying details out of the frame. Save a short clip in Studio, give it a familiar name and let the box sync. Watch it together, try the water lab and record a prediction. With the assistant enabled, ask why a boat floats. Repeat the experiment with more cargo.

Studio defaults to local eSpeak NG speech and disables recognition and chat on fresh installations. `--offline-voice` adds Vosk and Piper. For local conversation, configure a tool-capable Ollama model separately. DeepSeek, OpenAI, Qwen, compatible endpoints and Doubao speech are optional. See [providers](../tools/studio/PROVIDERS.md), [voices](../tools/VOICES.md) and [privacy](PRIVACY.md) before enabling external services.

[UI and gesture handling](../components/app_hello/README.md) · [Device sync](../components/app_link/README.md) · [Allowed assistant actions](../tools/studio/agent_tools.py) · [Preference storage](../tools/studio/agent_memory.py) · [Contribute](../CONTRIBUTING.md)

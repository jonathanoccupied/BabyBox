**English** · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Español](README.es.md) · [Français](README.fr.md) · [Deutsch](README.de.md) · [Português (Brasil)](README.pt-BR.md)

![BabyBox · Learn and play together, offline](docs/assets/cover-global.png)

[Install the device](docs/DEVICE.md) · [Install Studio](docs/INSTALL.md) · [Activities](docs/LEARN.md) · [Voices](tools/VOICES.md) · [AI and speech](tools/studio/PROVIDERS.md) · [Privacy](docs/PRIVACY.md) · [Firmware](docs/BUILD.md)

# BabyBox

**A Mandarin learning box, a hands-on science lab and a family media player for ESP-Mosaico.** Pick 鱼 (*yú*, fish) from two characters. Try floating a toy boat. Ask the bear why steel ships float, then record your own explanation for someone at home.

### Start on Mosaico · 2.1.0-dev

**Tap the paper boat below the bear.** A Mandarin voice asks where to take a fallen star. Choose the lighthouse or the duck. When fog rolls in, will you ring a bell or follow a firefly? Each scene waits for a picture choice. Tap the speaker to listen again or the house to leave. No reading, account, microphone or Studio required.

<img src="docs/assets/device-story-home.png" width="32%" alt="Paper boat below the bear"> <img src="docs/assets/device-story.png" width="32%" alt="Choose a lighthouse or a duck"> <img src="docs/assets/device-story-ending.png" width="32%" alt="The duck follows a reflection home">

These are native Mosaico simulator captures. Tap the **red ball above the bear** for five toys, the **book** for two packs of 21 characters in total or the **flask** for 135 experiments with 41 spoken hints in the advanced levels. [Family activities](docs/LEARN.md)

**Choose your version.** These additions require a [complete development build](docs/BUILD.md) from this branch. The published **v2.0.0** download and its USB wizard below predate them. Home pairing requires a private build. [Validation status](docs/QUALITY.md)

**Parent preview.** Open `BabyBox-Lite.html` to try the ball challenge and story in a browser or organize reading cards. Progress stays separate from the device. To build it from source, run `npm ci && npm run build:offline` with Node.js 24 and Python 3.10+ from the root. The first build needs internet access. Open `build-release/BabyBox-Lite.html` and export important marks for backup.

### Use the published release

[Download the offline firmware](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [Download Studio source (ZIP)](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip) · [Try Studio on a computer](#try-studio-without-a-device) · [Explore all features](docs/FEATURES.md)

- **On the box** — nine starter characters, all 135 experiments, local messages and fixed voice commands work offline.
- **With a paired Studio** — add your own videos, songs and photos, exchange messages and follow a course of 3,000 characters and 635 words and phrases.
- **With speech recognition and a model** — ask follow-up questions, request media in Mandarin and choose which preferences to remember. Local options are available for every step.

The device and Studio use Simplified Chinese. Lessons and spoken prompts are in Mandarin. The language bar above switches the documentation. No cloud account or paid voice service is required.

## 1 · Install on ESP-Mosaico

**Play offline** with nine starter characters, all 135 science levels, voice recording and fixed Mandarin commands. Back up the device before updating.

- **Install now over USB.** Download [BabyBox-2.0.0.irisfw](https://github.com/jonathanoccupied/BabyBox/releases/download/v2.0.0/BabyBox-2.0.0.irisfw) and the [checksums and notices](https://github.com/jonathanoccupied/BabyBox/releases/tag/v2.0.0). Follow the [USB walkthrough](docs/DEVICE.md) to check the file, select the device and run `iris system-update --bundle`. No compilation is needed. Never write the package as a raw flash image. Look for the bear, then tap the book to try 鱼.
- **From the community, once approved.** Get BabyBox’s six-digit code from its listing. With the device off, hold Power to enter Vibe Mode, connect under **Settings → Wi-Fi** and choose **Download**. Enter the code, check the title, download and select **Run**. [Check your bootloader’s button mapping](docs/DEVICE.md).
- **Want family sync?** Start with the [home setup](#connect-the-box-at-home). You can skip the standalone install. The public firmware contains no home server address.

## 2 · Install BabyBox Studio

| Where | What you get | Start here |
| --- | --- | --- |
| Home computer or NAS | Full Studio, pairing, media conversion, messages, reading history and optional voice AI | [Docker on your LAN](#connect-the-box-at-home) |
| This computer | Explore the course, import media, trim video. No device required. | [Docker demo](#try-studio-without-a-device) or [local Python](#local-python-without-docker) |
| Cloudflare | Studio Lite with printable study cards and a browser-local media library. No pairing, transcoding or AI. | [One-click setup](docs/CLOUDFLARE.md) |

[![Deploy Studio Lite to Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

The button creates a public site in your own account. Practice marks and imported files stay in the current browser. Clearing site data removes them.

### Try Studio without a device

[Download the latest Studio source](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip), extract the entire ZIP and open a terminal in the folder containing `babybox.py`. Use Python 3.10+ (3.12 recommended) and start Docker with Compose v2.20+. The launcher builds and starts the container.

```sh
python3 babybox.py
```

On Windows, double-click `Start.cmd` or run `py babybox.py`. On macOS you can also run `./Start.command`. Stop the demo with `python3 babybox.py --stop`.

### Local Python without Docker

Use the **main** source folder on macOS or Linux. Install Python 3.12 with venv, OpenSSL and FFmpeg including ffprobe. Run as a regular user. This version runs in the foreground on this computer only and has no voice services. Press Ctrl+C to stop.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

**Sign in to either demo.** Run one at a time. Open [https://127.0.0.1:8845](https://127.0.0.1:8845) and compare the certificate fingerprint with the terminal output. Sign in as `parent` with the password from the file indicated there. Look under **识字进度 → 看图启蒙** for 鱼, 山 and 小. Try adding a drawing under **素材库 → 添加素材**. Each demo starts with its own empty library.

### Connect the box at home

On a computer or NAS running Docker, replace `LAN_IP` with **the Studio host’s private IPv4 address**. For device builds use a [Git clone](docs/BUILD.md). The first launch downloads dependencies. Optional local speech models are downloaded once.

```sh
python3 babybox.py --lan LAN_IP --offline-voice --firmware-header
```

1. Open the HTTPS address printed by the launcher on port 8845. Verify the certificate and sign in as `parent` with the LAN password. Keep ports 8844 and 8845 private.
2. Follow [build and USB pairing](docs/BUILD.md) to place `build-local/studio.h` in your SDK project, build and install a private package, set up Wi-Fi, then pair using the filtered USB log. Use the same host and voice options for pairing.
3. Upload a test picture, wait for sync and open the album on the box. The command above enables Vosk and Piper. Configure chat separately. See [installation, backups and stopping Studio](docs/INSTALL.md).

## Explore the features

### What children can do on the box

<img src="docs/assets/device.png" width="24%" alt="Home"> <img src="docs/assets/reading.png" width="24%" alt="Find the fish"> <img src="docs/assets/ramp.png" width="24%" alt="Ramp challenge"> <img src="docs/assets/pond.png" width="24%" alt="Sink or float">

| Activity | How it works |
| --- | --- |
| Talk to the bear | Tap the bear, Xiaote, on the home screen. With firmware built from `main`, you can also say **小特小特** (*Xiǎotè Xiǎotè*) or **你好小特** (*Nǐ hǎo Xiǎotè*) in Mandarin. Voice wake-up works only on the home screen. Wait for Xiaote to greet you before asking. Try the fixed command “听歌” (play music). With the assistant configured, say “打开相册” (open the album), request a song or video by topic, set the volume or ask a question. |
| Remember a favorite | Try “记住我最喜欢蓝色” (remember that I like blue best). The assistant can recall, update and forget five kinds of preferences shared by one device. It can also reuse up to three exchanges within 90 seconds in the same session. |
| Watch a video | Open the TV, pick a thumbnail, tap the center to pause or resume and swipe up or down to change videos. |
| Listen and browse photos | Tap the headphones for music and stories. Playback can continue while browsing the photo album. Swipe sideways between media categories. The standalone box includes a train sound. The family library starts empty. |
| Leave a message | Open the recorder, then tap the microphone to record up to 20 seconds. Swipe left from home to replay messages with a waveform. A voice command can open the recorder. Recording starts with a tap. |
| Read together | Tap the book. Listen, choose between two characters and replay the stroke animation. Each round has three questions. |
| Run an experiment | Tap the flask or swipe right to explore balls, water, balance, light and engineering. Every level works by touch. Some also respond to tilt. Progress stays on the box. |
| Adjust the device | The orange AI button opens volume, brightness, screen timeout and Wi-Fi settings. |

**Power saving in source builds.** Press the orange AI button to set the screen timeout. The default is 1 minute. One tap wakes the display. On battery, the box shuts down after about 10 more idle minutes. Music keeps playing with the screen off.

### What parents can do in Studio

- **Curate a library.** Drop in several files, play a preview, edit titles and aliases and check the square photo crop. Studio prepares the files for the box. Save a short video clip without replacing the original.
- **Manage playback.** Enable or pause individual items. Changes reach the device on its next successful sync. Available cached media can play offline.
- **Send a reply.** Record up to 60 seconds in the browser, listen back and upload. Messages copied from the box start with playback disabled in Studio.
- **Follow reading progress.** See first attempts and hints from the last seven days, review dates and practice by character or phrase. [View a sample report](docs/assets/progress.png).
- **Check the setup.** See pairing, recognition, chat and voice settings separately. Configure providers on the host.

[Device and Studio walkthrough](docs/FEATURES.md) · [Try a family activity](docs/LEARN.md)

![BabyBox Studio showing a sample video, music, picture and paused voice message](docs/assets/studio.png)

## Choose a voice and an optional conversation service

The device plays bundled Mandarin prompts. Studio reads dynamic replies locally with **eSpeak NG** by default, with gentle, bright and calm presets. **Piper** is another local option. For conversations, combine **Vosk** recognition and a local **Ollama** model, or choose DeepSeek, OpenAI, Qwen or a compatible service. Doubao recognition and speech synthesis are optional.

Open **使用指南** (getting started) in Studio to check pairing, recognition, chat and speech synthesis separately. A cloud service may receive audio or text and may charge for requests. Review [privacy](docs/PRIVACY.md), [voice options](tools/VOICES.md) and [provider configuration](tools/studio/PROVIDERS.md) before enabling one.

## Help improve BabyBox

Pronunciation corrections, new family activities and easier installation paths are welcome. Include the version, steps to reproduce and expected and actual results. Use synthetic examples. Keep children's information, device identifiers, addresses and credentials private. See [course notes](tools/studio/LESSONS.md) for sources and separate licenses.

[Device interaction code](components/app_hello/) · [Studio source](tools/studio/) · [Build and test](docs/BUILD.md)

[Contributing](CONTRIBUTING.md) · [Release notes](CHANGELOG.md) · [Security](SECURITY.md) · [Licenses and credits](THIRD_PARTY.md)

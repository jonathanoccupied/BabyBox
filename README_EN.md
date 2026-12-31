![BabyBox · Learn and play together, offline](docs/assets/cover.png)

[简体中文](README.md) · [Installation](docs/INSTALL.md) · [Activities](docs/LEARN.md) · [Voices](tools/VOICES.md) · [AI and speech](tools/studio/PROVIDERS.md) · [Privacy](docs/PRIVACY.md) · [Firmware](docs/BUILD.md)

# BabyBox

**Turn an ESP-Mosaico into a little learning box for the family.** Tap the book to hear 鱼 (*yú*, fish), then look for it in a picture book. Swipe right into the lab, put a ball on a ramp and guess whether it will ring the bell.

The first Chinese reading activities, all the science experiments and voice recording work offline. Parents can run **BabyBox Studio** on a computer or NAS to choose photos, videos, music and messages and follow reading progress. **No cloud account or paid voice service is required.** The interface and spoken lessons are in Mandarin Chinese.

## Try Studio without a device

Install Python 3.10+ and Docker with Compose v2. Start Docker and run this command in the folder containing `babybox.py`. The first build downloads dependencies.

```sh
python3 babybox.py
```

On Windows, run `py babybox.py` in PowerShell.

1. Open [https://127.0.0.1:8845](https://127.0.0.1:8845) on the same computer. Compare the self-signed certificate fingerprint with the one in the terminal. Sign in as `parent` using the password in the file indicated by the launcher.
2. Open **识字进度** (reading progress) and look under **看图启蒙** (picture words). Look for 鱼, 山 and 小. You can browse the character list before pairing.
3. Return to **素材库** (library) and choose **添加素材** (add media). Try uploading a drawing. The demo and LAN deployments have separate libraries. A fresh library starts empty. The screenshot below uses sample data.

![BabyBox Studio showing a sample video, music, picture and paused voice message](docs/assets/studio.png)

## Connect the box at home

To serve Studio on a home computer or NAS, replace the placeholder with the LAN IPv4 address of **the computer running Studio**. The offline voice models need a one-time download.

```sh
python3 babybox.py --lan <host-LAN-IPv4> --offline-voice
```

This starts Studio with local Vosk and Piper. Set up AI chat separately. To sync the device, install the matching ESP-Mosaico firmware, set up Wi-Fi and pair it with Studio. Follow the [installation guide](docs/INSTALL.md) for deployment, certificates and accounts, and the [firmware guide](docs/BUILD.md) for the device. Keep both services on a trusted network, away from the public internet.

| Activity | From the device home screen | Availability |
| --- | --- | --- |
| Recognize a character | Tap the book, listen, choose one of two answers, then watch the strokes appear. Each round has three questions. | 9 starter characters on the box. Pair to continue through 3,000 characters and 635 words and phrases. |
| Explore science | Tap the flask or swipe right for balls, water, balance, light and engineering. | All 135 levels work offline with touch controls. |
| Leave a message | Open the microphone page, then tap the center microphone to record. Swipe left from home to listen. | Record and play back offline. Messages sync after pairing. |
| Share photos and stories | Start with the TV or headphones and swipe sideways to switch categories. | New media comes from Studio. Cached items can play offline. |

The [family activity guide](docs/LEARN.md) explains how to try a first lesson, interpret reading progress and repeat an experiment away from the screen.

## Choose a voice and an optional conversation service

The device plays bundled Mandarin prompts. Studio reads dynamic replies locally with **eSpeak NG** by default, with gentle, bright and calm presets. **Piper** is another local option. For conversations, combine **Vosk** recognition and a local **Ollama** model, or choose DeepSeek, OpenAI, Qwen or a compatible service. Doubao recognition and speech synthesis are optional.

Open **使用指南** (getting started) in Studio to check pairing, recognition, chat and speech synthesis separately. A cloud service may receive audio or text and may charge for requests. Review [privacy](docs/PRIVACY.md), [voice options](tools/VOICES.md) and [provider configuration](tools/studio/PROVIDERS.md) before enabling one.

## Help improve BabyBox

Pronunciation corrections, new family activities and easier installation paths are welcome. Include the version, steps to reproduce and expected and actual results. Use synthetic examples. Keep children's information, device identifiers, addresses and credentials private. See [course notes](tools/studio/LESSONS.md) for sources and separate licenses.

[Device interaction code](components/app_hello/) · [Studio source](tools/studio/) · [Build and test](docs/BUILD.md)

[Contributing](CONTRIBUTING.md) · [Release notes](CHANGELOG.md) · [Security](SECURITY.md) · [Licenses and credits](THIRD_PARTY.md)

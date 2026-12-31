# BabyBox Studio · First launch

**English** · [简体中文](INSTALL.zh-CN.md)

[Home](../README.md) · [Family activities](LEARN.md) · [Install a box](DEVICE.md) · [Firmware and USB pairing](BUILD.md) · [Privacy](PRIVACY.md)

## Choose how to start

| What you have | How to start | Who can connect |
| --- | --- | --- |
| Just an ESP-Mosaico | Back up the device. Download the [offline system update and checksums](https://github.com/jonathanoccupied/BabyBox/releases/latest) or [build locally](BUILD.md). | Offline recording, experiments and nine cards on v2.0.0. This development build adds 12 cards. |
| Mac | Open Docker Desktop or OrbStack and run `./Start.command`. | This computer only |
| Windows | Start Docker Desktop in Linux container mode and double-click `Start.cmd`. | This computer only |
| Linux | Run `python3 babybox.py`. | This computer only |
| Home computer, NAS or mini PC | Run `python3 babybox.py --lan LAN_IP --offline-voice` with the host’s private IPv4 address in place of `LAN_IP`. | Your trusted local network. Pair the device to sync. |
| Mac or Linux without Docker | Install the dependencies below and run `python3 babybox.py --local`. | This computer only, no pairing |
| Just a browser | [Deploy Studio Lite to Cloudflare](CLOUDFLARE.md) | Public site, browser-local data, no pairing |

## Without Docker on macOS or Linux

[Download the main branch ZIP](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip) and extract it. Use Python 3.12 with venv, pip and scrypt, plus `openssl`, `ffmpeg` and `ffprobe` on your PATH. A Homebrew installation can use `brew install python@3.12 ffmpeg openssl@3`. On Ubuntu 24.04 use `sudo apt install python3-venv ffmpeg openssl`. Run Studio as a regular user. In the directory containing `babybox.py`, run the following commands.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

The first install needs an internet connection. To restart, activate the same environment and run the last command. Press Ctrl+C to stop. The server binds only to `127.0.0.1:8845`. Check the certificate and use the login steps below. The default password file is `~/.babybox/local/password.txt` and the library is in `~/.babybox/local/media`. This mode permits course browsing and media editing. Only import trusted files. Pairing, device sync, voice services and chat are disabled. Stop either demo before starting the other.

## With Docker Compose

For the Docker version, [download the source ZIP](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip) and extract the whole folder. Open the folder containing `babybox.py`. You need Python 3.10+ with OpenSSL and scrypt, Docker Engine and Compose v2.20+. Run `docker compose version` to check. The first build downloads base images and public dependencies. If you request models, the installer also downloads them from public sources and checks their digests. If the `openssl` command is missing, the launcher tries to generate the certificate inside Docker. You can start without a paid API.

The launcher generates credentials, builds the image from source and starts [the Compose service](../tools/studio/compose.yml) with the correct address, private directory and volume. Run from the extracted source directory. For a demo, run this command.

```sh
python3 babybox.py
```

The current Compose setup reserves 2 GiB of free space by default. For an upload, allow at least twice the upload size **in addition to that reserve**. To change the reserve, set `BABYBOX_RESERVE_GIB` to at least 1 GiB. Older deployments running the service directly still reserve 30 GiB when the variable is unset.

## A three-minute tour of Studio

1. Wait for the **BabyBox Studio** URL, then open [Studio on this computer](https://127.0.0.1:8845/). In LAN mode, use the URL on the last line of the terminal output.
2. Open the certificate details in your browser. Compare its SHA-256 fingerprint with the one in your local terminal, ignoring case and colons. Accept the self-signed certificate for this site only if they match. The certificate lasts two years. You do not need to install a system-wide root certificate.
3. Sign in as `parent`. The terminal tells you where to find `password.txt`. Keep it private. Refreshing the page leaves HTTP Basic authentication active. On a shared computer, use a private window and close all private windows when you finish.
4. Open **识字进度** (reading progress) to browse the character list. Try adding a drawing to **素材库** (media library). You will only see real practice records after pairing.

## Connect Studio to your home network

Reserve a stable private IPv4 address for the Studio host. Replace `LAN_IP` below with that address and make sure Docker can bind to it. The device connects over HTTPS on port 8844. Parents use HTTPS on port 8845 in a browser. Keep both ports off the public internet and disable automatic forwarding for them on your router.

```sh
python3 babybox.py --lan LAN_IP --offline-voice --preset gentle
```

Choose `gentle`, `bright` or `calm`. Each preset adjusts speed, pitch or rhythm within the selected engine. Omit `--offline-voice` for a lighter setup with local eSpeak NG narration and speech recognition disabled. The full setup uses Piper and Vosk. Both can run offline once installed. Choose a chat model separately in [Local Ollama and other providers](../tools/studio/PROVIDERS.md). For pre-downloaded models, use `--cache DIRECTORY` as described in the [voice guide](../tools/VOICES.md).

**LAN pairing requires a private firmware build.** The generic firmware contains no home address or certificate. Follow the [build guide](BUILD.md) to prepare the device project, then run the launcher there with `--firmware-header` added to the command above. If your NAS and build computer are separate, run the command in the source folder on the NAS. Copy only `build-local/studio.h` to the same relative location on the build computer. Compile and install the firmware, connect the device and capture a USB log in JSON format. Keep the log in a private directory.

```sh
python3 babybox.py --lan LAN_IP --offline-voice --pair /path/to/usb.json
```

The launcher extracts only the device fingerprint. It refuses to overwrite a different address or device. Before replacing a device, back up the old data separately and confirm who it belongs to. Check the connection indicator in Studio after pairing. If the device cannot reach the host, check guest Wi-Fi isolation, the NAS firewall and the address Docker is listening on.

## Everyday tasks

| Task | Command or location |
| --- | --- |
| Stop the local demo | `python3 babybox.py --stop` |
| Stop the home deployment | `python3 babybox.py --lan LAN_IP --stop` |
| Upgrade | Back up first, update the source and relaunch with the same arguments and environment variables. |
| Prepare configuration only | Add `--prepare-only` to the launch command. |
| Find the state directory | Look under `.babybox/demo` or `.babybox/lan` in your home directory. Use `--state` to choose a location outside the repository. |
| Find the media volume | Docker volume `babybox_demo_media` or `babybox_lan_media` |
| Find credentials | Each service has its own file in `private/` under the corresponding state directory. Never publish this directory. |

Run only one instance of each mode per Docker Engine. The `--state` flag changes where Studio stores configuration. The media volume stays the same. The default CPU limit is one core. If you change `BABYBOX_CPUS`, stay within Docker’s CPU allocation. On Linux, use a regular user account and a dedicated folder. A NAS must support Docker Compose and directory mounts. If you already use a reverse proxy or an older deployment, check mounts, users and ports before renaming anything to avoid overwriting data.

Stop Studio before backing up. Save both the full state directory and the media volume, and treat both as sensitive. Restore using the same address, directory and volume name. If the certificate, IP address or device changes, build and pair again. Stopping or removing a container leaves its data in place. Read the [privacy guide](PRIVACY.md) before passing on the device.

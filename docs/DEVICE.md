# Install BabyBox on ESP-Mosaico

**English** · [简体中文](DEVICE.zh-CN.md)

[Home](../README.md) · [What works offline](FEATURES.md) · [Install Studio](INSTALL.md)

**Use USB today for standalone play.** The public firmware includes nine starter characters, 135 science challenges and the recorder. For media sync or the full course, go straight to the [private build and USB pairing guide](BUILD.md). The public package has no connection to a home server.

## Optional graphical guide in source checkouts

**Experimental. Physical installation and cross-platform support are unverified.** This installs the standalone **v2.0.0 release** only. It excludes features under development. Use a Git checkout containing [install_guide.py](../tools/install_guide.py), Python 3.10+ with Tk, Git, pip and internet access. The SDK path must have no spaces. If using an older archive or missing Tk, see the manual instructions below. The guide uses Simplified Chinese.

From the repository root run `python3 tools/install_guide.py` or `py tools/install_guide.py` on Windows. Opening the window does not access a device.

1. Download and verify the fixed release, or select the file linked below. The guide checks SHA-256 in memory. Keep the previous installer and back up your files yourself.
2. Connect just one board in Vibe Mode. Click **准备固定版 SDK，检查单台 USB 设备**. This prepares the pinned SDK in `.babybox-install/sdk` under your home directory, starts the project Gateway and reads the USB identity and inventory. Unknown layout hashes, missing v2 compatibility fields and conflicting ownership stop the process. Do not erase a board to work around a failed check.
3. Review the identifier and endpoint. Confirm the backup, select **核对设备并安装一次** and confirm the final dialog. The guide checks the target again before submitting one system update. Maintain USB and power. Check the bear, spoken prompts and experiments on the box after verification.

**If interrupted**, the guide keeps the local operation ID, target, boot ID and hashes in `.babybox-install/pending.json` and locks out retries. Reopen the guide and select **查询原操作** to verify the original operation. Check the original SDK logs if its identifier is missing. Leave the lock in place and follow the troubleshooting notes below. Never retry manually with an unresolved operation. Keep identifiers and logs private.

## USB · Install the release without compiling

Use a compatible ESP-Mosaico ESP32-S31 with working Vibe Mode and the 0.2 layout. Back up personal data and keep the previous installer. For a blank board or older layout, start with the [official setup and migration instructions](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/device-modes.md). Never erase the chip or flash the archive as a raw image.

**1. Download and check.** Save [BabyBox-2.0.0.irisfw](https://github.com/jonathanoccupied/BabyBox/releases/download/v2.0.0/BabyBox-2.0.0.irisfw) to `Downloads`. Keep the [checksums and licenses](https://github.com/jonathanoccupied/BabyBox/releases/tag/v2.0.0). Use Bash on macOS or Linux with Git, Python 3.10+, `venv`, pip and internet access. Run each block separately in the same shell. Stop on any error.

```bash
bundle="$HOME/Downloads/BabyBox-2.0.0.irisfw"
python3 - "$bundle" <<'PY'
import hashlib, pathlib, sys
digest = hashlib.sha256(pathlib.Path(sys.argv[1]).read_bytes()).hexdigest()
if digest != "2530ec5fee7af6ca6212aaccc2f3883f47d3bea8786505e207f642e1e3631634":
    sys.exit("SHA-256 mismatch")
print("SHA-256 OK")
PY
```

**2. Prepare the installer.** After `SHA-256 OK`, start in an empty directory with no spaces in its path. This creates an isolated copy of the pinned Mosaico tools. No ESP-IDF build is needed.

```bash
git clone --depth 1 --branch v2.0.0 https://github.com/jonathanoccupied/BabyBox.git BabyBox
python3 BabyBox/tools/workspace.py babybox-sdk
cd babybox-sdk/projects/babybox
```

**3. Check the device.** Connect only the intended board over a USB data cable. Power it on. The first scan may download Python dependencies. Stop if another project owns the device or an update is in progress.

```bash
python3 ../../mosaico.py iris status --all --json
python3 ../../mosaico.py iris list --details
```

Enter the USB endpoint shown after `Endpoint:`, without the state or owner fields. Check the live `device_id` and record `boot_id` privately.

```bash
read -r -p "USB endpoint: " endpoint
test -n "$endpoint" && python3 ../../mosaico.py iris device-status --endpoint "$endpoint" --json
```

**4. Install once.** Check the identity before entering the live Device ID below. This writes the system update. Keep power and USB connected until it finishes. The pinned CLI selects the project from the current directory. Do not add `--project` or `--skip-build` to `--bundle`.

```bash
read -r -p "Device ID: " device
test -n "$device" && python3 ../../mosaico.py iris system-update --bundle "$bundle" --device-id "$device" --endpoint "$endpoint" --json
```

**5. Check the result.** After success, run the following and look for the same device, a new boot ID and a healthy application. On the bear home screen, tap the book to hear a word, then try the flask.

```bash
python3 ../../mosaico.py iris device-status --device-id "$device" --json
```

If interrupted or marked `outcome_unknown`, keep the operation ID. Run `python3 ../../mosaico.py iris operation-status "$operation_id" --json` after setting `operation_id` to that ID. Check `operation.status` and follow the [recovery instructions](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/mosaico-cli.md) before retrying. Keep logs and identifiers private.

## Community · Once a six-digit code is available

BabyBox is awaiting review. Once the listing is public, copy its six-digit IDEA code, including any leading zeros.

1. Follow [Mosaico’s illustrated guide](https://mosaico.ai/en/guide/install). With power off, hold the bottom-right **Power** button to enter Vibe Mode. On the [pinned SDK bootloader](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/device-modes.md), hold **AI** while powering on and release it when Vibe Mode appears. Leave **Boot** alone.
2. Connect under **Settings → Wi-Fi**. Tap **Download** (also called **Download Ideas**) or swipe left and choose **Add IDEA**.
3. Enter the code, verify the name and compatibility, then download. Choose **Run** separately. If asked, select BabyBox as the startup app. Check the next startup with a short press of **Power**.

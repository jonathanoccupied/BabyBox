# BabyBox · Build firmware and pair over USB

**English** · [简体中文](BUILD.zh-CN.md)

[Home](../README.md) · [Chat and recognition](../tools/studio/PROVIDERS.md) · [Connection and caching](../components/app_link/README.md) · [English quick reference](#english-quick-reference)

These instructions are for the ESP-Mosaico ESP32-S31 development board. If you only want to try Studio, use the [installation guide](INSTALL.md) instead. Leave USB disconnected through steps 1–4. Step 5 is the first one that uses the device. Run the commands in order in one Bash session on macOS or Linux. Choose a dedicated development directory with no spaces in its path.

| Goal | Steps | Result |
| --- | --- | --- |
| Preview locally | 1, 2 and the configuration and simulator commands in 4 | Interactive preview on your computer |
| Build a generic offline package | 1, 2 and 4 | Update bundle with no household configuration |
| Connect to your own Studio | 1–6 | A device bound to your Studio only |

## 1 · Prepare a separate workspace

Start at the root of a **Git clone** of BabyBox. You need Git, Python 3.10+, CMake, a native C/C++ compiler, FFmpeg and ffprobe. The first download needs internet access. The setup helper uses only the Python standard library.

```bash
python3 tools/workspace.py ../babybox-sdk
cd ../babybox-sdk
app=projects/babybox
git submodule status
```

The [workspace helper](../tools/workspace.py) checks out the SDK revisions below and exports the current application commit into `projects/babybox/`. This layout lets CMake find the dependencies outside the application directory. The export excludes repository history, uncommitted changes and untracked files. A GitHub source ZIP lacks the required commit information. If you already have the matching SDK locally, replace the first command with `python3 tools/workspace.py ../babybox-sdk --from-sdk /path/to/sdk` to prepare the workspace offline.

| Dependency | Pinned revision |
| --- | --- |
| [ESP-Mosaico Vibe](https://github.com/esp-mosaico/esp-mosaico-vibe/tree/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45) | `1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45` |
| [BSP](https://github.com/esp-mosaico/esp-mosaico-bsp/tree/5f88b91e1be055d1d3674364123b2779a1758377) | `5f88b91e1be055d1d3674364123b2779a1758377` |
| [Tools and ESP-Iris](https://github.com/esp-mosaico/esp-mosaico-utils/tree/f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1) | `f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1` |
| [ESP-IDF](https://github.com/espressif/esp-idf/tree/7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe) | `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe` |

Running the helper again checks versions and preserves the existing workspace. It does not refresh the exported application. After changes, commit them in the original repository and choose a new destination. Keep the old workspace for rollback. If the original path contains spaces, choose a separate destination such as `"$HOME/babybox-sdk"` and adjust `cd` accordingly. Run the remaining commands from the generated SDK root.

## 2 · Select ESP-IDF

If you already have the revision in the table, activate it and go straight to the checks below. For a new installation, follow the [official setup guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/linux-macos-setup.html) for system dependencies, then install the pinned revision in a new directory. Keep any other ESP-IDF installations intact.

```bash
git init ../babybox-idf
git -C ../babybox-idf remote add origin https://github.com/espressif/esp-idf.git
git -C ../babybox-idf fetch --depth=1 origin 7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe
git -C ../babybox-idf checkout --detach FETCH_HEAD
git -C ../babybox-idf submodule update --init --recursive
../babybox-idf/install.sh esp32s31
. ../babybox-idf/export.sh
```

Check that the revision matches the table above. Resolve mismatches and any errors reported by `doctor` before continuing.

```bash
git -C "$IDF_PATH" rev-parse HEAD
runner=submodule/esp-mosaico-utils/mosaico-tools/skills/idf-low-noise-build/scripts/idf_low_noise_build.py
python3 "$runner" --project "$app" doctor
```

## 3 · Optionally connect your home Studio

**For generic firmware, skip this step.** Make sure `projects/babybox/build-local/` is absent. That directory can contain legacy settings and family voice files. Always start a public build in a fresh workspace.

For home use, reserve a stable LAN IPv4 address for the Studio host. The example assumes one computer builds the firmware and runs Studio with Docker Compose. Enter the host’s actual LAN address. The device needs to reach it directly. Demo mode listens only on the loopback address, so you cannot pair a device with it.

```bash
read -r -p "Studio LAN IPv4: " studio_ip
python3 "$app/babybox.py" --lan "$studio_ip" --firmware-header
```

On first launch, Studio generates a local certificate and administrator credentials in a private directory on the host. Verify the certificate fingerprint against the terminal output before signing in. The application header `build-local/studio.h` contains only the address, public certificate and `STUDIO_AGENT=1`. The device contacts only its paired Studio. Model credentials stay on the server. Never put a legacy `setup.h` alongside this header.

Offline narration alone needs no cloud service. For local Mandarin recognition and Piper narration, append `--offline-voice` to both the launch command above and the pairing command in step 6. Choose a local or cloud model separately using the [chat guide](../tools/studio/PROVIDERS.md).

If Studio runs on a separate host, run the same launcher command from the BabyBox copy on that host. Transfer only the generated `build-local/studio.h` over a trusted channel to `projects/babybox/build-local/studio.h` on the build computer. Keep private keys, passwords and private mount directories on the Studio host. If the Studio address or certificate changes, regenerate the header and rebuild the firmware.

## 4 · Configure, preview and package

Install the Iris packaging dependencies in an isolated Python environment, then resolve the application components. The first run downloads dependencies from the component registry.

```bash
python3 -m venv .tools/iris-bundle
iris_python="$PWD/.tools/iris-bundle/bin/python"
"$iris_python" -m pip install -r submodule/esp-mosaico-utils/ESP-Iris/components/esp_iris/tools/requirements.lock
idf.py -C "$app" -D IDF_TARGET=esp32s31 -D "ESP_IRIS_PYTHON=$iris_python" reconfigure
```

**Check this development build.** Look for a red ball above the bear and a paper boat below. Tap the boat, then the duck, fog, firefly and sky. Look for the star’s reflection, tap the speaker to repeat the line and tap the house to leave. Keep the UI, application and resources together in a full bundle from one build, even if two builds share the same version number.

The preview runs the native C interface. The first command performs a three-second smoke test. The second starts the interactive preview. Open the URL printed in the terminal to try touch input, back navigation, page changes and learning activities. Press Ctrl+C to exit. Check the microphone, speaker, display refresh, Wi-Fi and persistent storage separately on real hardware.

```bash
python3 mosaico.py project sim --project "$app" --headless --duration 3
python3 mosaico.py project sim --project "$app" --interactive
```

**Optional silent story check.** From the SDK root, start the simulator as shown below. This process decodes reading, lab and story speech and logs sample counts without opening a speaker. Other runs keep their usual audio settings.

```bash
mkdir -p "$app/build-tests"
BABYBOX_SIM_SILENT=1 python3 mosaico.py project sim --project "$app" --interactive 2>&1 | tee "$app/build-tests/story-sim.log"
```

In another terminal at the SDK root, use an environment with Playwright, Pillow and Chrome. Substitute the local URL printed by the simulator. Leave the preview untouched while the test checks all 16 routes, speech lengths for 13 captions, alternate endings, replay, back and exit. Press Ctrl+C in the original terminal when done.

```bash
cd projects/babybox
python3 tests/story_touch.py --url http://127.0.0.1:3222/ --sim-log build-tests/story-sim.log
```

Build the application and the full system update bundle. The bundle includes models and local media. Building it leaves the device untouched.

```bash
python3 "$runner" --project "$app" build
cmake --build "$app/build" --target system-update-bundle
bundle="$app/build/babybox-system-update.irisfw"
test -s "$bundle"
python3 "$app/tools/check_bundle.py" "$bundle" --version 2.1.0-dev
```

The development build moves the illustrations to the read-only content partition. Use the entire matching bundle. Mixing versions or flashing just the application can break reading. The final command checks local partition targets, capacity, hashes and application version. It cannot authenticate a publisher. Use a fresh build directory per version to avoid inheriting old sdkconfig settings.

Keep any build that uses a household header private. Never publish raw build directories, logs or debug symbols. Check any release candidate for local paths, private addresses, certificates, credentials and personal media.

## 5 · Update over USB

**This step writes to the device.** Proceed only with a board already running ESP-Mosaico whose identity you can verify. For a blank or unverified board, read the upstream guides to [device modes](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/device-modes.md) and [first installation](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/project-init.md) first. Back up user data and preserve Vibe Mode and existing credentials. Do not erase the entire flash chip.

Connect the target board with a USB data cable. Check that no other project owns it and no update is running before selecting it. Confirm the live Device ID, Boot ID and mode. A discovery list alone cannot verify live status. If ownership conflicts, coordinate with the original workspace before proceeding. Do not force a takeover.

```bash
python3 mosaico.py iris status --all --json
python3 mosaico.py iris list --project "$app" --details --json
read -r -p "Device ID: " device
python3 mosaico.py iris claim --project "$app" --device-id "$device" --json
python3 mosaico.py iris device-status --project "$app" --device-id "$device" --json
```

Once you have confirmed both the target and the bundle, run a single full system update. Keep the device connected until Vibe Mode finishes the update and returns to the application. Verify that the Device ID is unchanged, the Boot ID has changed after reboot and the application is running normally.

```bash
python3 mosaico.py iris system-update --project "$app" --device-id "$device" --skip-build --json
python3 mosaico.py iris device-status --project "$app" --device-id "$device" --json
```

If the operation is interrupted or reports `outcome_unknown`, save the operation ID. Check the original operation first with `python3 mosaico.py iris operation-status "$operation_id" --project "$app" --json`. If you need further verification, run `iris operation-reconcile` with that same ID. Do not write again until you know the outcome. See the [upstream CLI guide](https://github.com/esp-mosaico/esp-mosaico-vibe/blob/1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45/docs/mosaico-cli_CN.md) (in Chinese).

## 6 · Pair and verify

Only follow this step if you enabled Studio in step 3. Configure Wi-Fi in Vibe Mode and return to BabyBox. Extract the pairing fingerprint from the verified USB session. The log contains one JSON record per line. Save it in a private temporary directory.

```bash
umask 077
pair_dir="$(mktemp -d)"
python3 mosaico.py iris logs --project "$app" --device-id "$device" --snapshot --grep pair_sha256 --json > "$pair_dir/USB.json"
python3 "$app/babybox.py" --lan "$studio_ip" --pair "$pair_dir/USB.json"
```

If Studio runs separately, securely transfer only this filtered file to the Studio host. Run `python3 babybox.py --lan "$studio_ip" --pair USB.json` from the application root there. Use the same host, private state directory and voice options for both launches. Pairing requires exactly one distinct fingerprint. If none appears, check the network connection and the current boot log. If you find fingerprints for multiple devices, isolate the target and capture the log again. Never publish the logs or overwrite an existing binding.

Check the pairing status in Studio. A “paired” status confirms only that a binding exists. Publish a test item to your box, then check sync, playback, pause and back navigation on the device. Verify that local content works offline and a test message survives a power cycle. If chat is enabled, test recognition, replies, narration and mid-response cancellation separately.

## English quick reference

Use Git to clone BabyBox. Run section 1 from the application root, then stay in the generated SDK root. The helper exports committed files into `projects/babybox`, preserves existing work and never updates an existing copy in place. Use a new destination for a changed source tree. Select the exact ESP-IDF revision in section 2 and run the environment check.

For a generic offline build, skip section 3 and use a fresh workspace with no `build-local` directory. For home use, section 3 creates the private Studio state and a local firmware header. Copy only the public header if you build on another host. Keep all paired binaries and logs private. Section 4 runs the interactive simulator and produces a complete bundle without touching hardware.

Section 5 writes to a previously identified board. Check Gateway ownership, live device identity and boot state first. Wait for a new boot on the same board and verify the application. Investigate any unknown operation before retrying. In section 6, pair from a filtered USB log on the Studio host, preserving the same LAN address and options. Check playback, local operation and voice on the actual device.

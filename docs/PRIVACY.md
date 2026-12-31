# Keeping family data private

**English** · [简体中文](PRIVACY.zh-CN.md)

[Installation](INSTALL.md) · [Optional providers](../tools/studio/PROVIDERS.md) · [Home](../README.md)

Explore BabyBox together the first time. Talk about a character on a page, an object nearby or something you just noticed. Leave real names, school locations, medical history, daily routines, home addresses and contact details out of prompts and media labels.

| How you use BabyBox | Where data goes | What parents can do |
| --- | --- | --- |
| Native demo | The local account holds the password, media and database under `.babybox/local`. | Use a regular account, import trusted files and back up that directory separately. |
| [Cloudflare Lite](CLOUDFLARE.md) | Public site. Marks and imported files stay in the browser and are visible to others using that profile. | Use a site you control. Keep originals and clear site data to remove local records. |
| Device on its own | The firmware includes the starter content. The device can store practice records and recordings. | Leave the device unpaired. Before passing it on, check recordings, Wi-Fi settings, practice records and pairing information. |
| Paired with Studio | A private HTTPS connection carries media, practice records, speech and sync data. The Studio media volume can contain originals, thumbnails, recordings, databases and saved memories. | Restrict access to your home network. Protect the host, media volume, administrator account and backups. |
| Offline speech | Piper or eSpeak NG generates speech on the host. Vosk recognizes speech there. | Check model sources and digests on first download. Turn off recognition if you do not need it. Never upload a child’s recording as an example. |
| Language model | When you select a provider, the model may receive transcripts, conversation history, tool results, media information and saved memories. | Chat is off by default. Prefer a local provider if you need chat. Check a cloud provider’s terms and retention settings before enabling it. |
| Optional cloud speech | When enabled, recognition may upload audio. Speech synthesis may send the text to read aloud. | New installations leave these services off. For older configurations, set each option explicitly and turn off automatic transcription. |

A conversational model may give a child an inaccurate or inappropriate answer. Stay with your child and turn off chat at any time. The standard lessons and experiments work without a language model. If the selected local speech service fails, BabyBox does not switch to a paid voice service automatically. Package downloads, updates, operating system connections and the Mosaico platform have their own network behavior.

## Recording backups in this development build

- **Off by default.** Update Studio and the paired firmware together. New firmware requests permission before reading messages for transfer. Older devices may still send audio, which new Studio rejects without permission. Older device and server pairs can upload automatically.
- **A separate decision.** Ask everyone recorded first. In 使用指南 → 盒子里的留言, opting in covers all previous and future messages on this device. Backups start with playback disabled. Transcription, assistant audio, practice sync and manual uploads are independent. External transcription may incur charges.
- **Stop in the same place.** Confirm 未开启. In-flight audio may still arrive. Existing copies, transcripts and external processing are unaffected. New pairings start disabled. A new parent granting permission can receive remaining messages from a former household.
- **Before a transfer**, disconnect sync and verify that personal data, pairing and network settings have been cleared using the manufacturer’s process. Local audio is unencrypted. Flashing an app alone is insufficient. Lite icons separate marks and challenges. Anyone sharing a browser can switch profiles. Guest marks disappear on reload or switching profiles. Protect exported files separately.

## Clearing data and sharing feedback

- **Pausing playback** leaves the original, device cache and backups intact. The library currently lets you pause an item, but it has no individual delete control.
- **To retire an installation**, back up your data, stop Studio and check which state directory and Docker volume belong to it. Follow your platform’s instructions to remove local data and revoke unused API keys. Follow the manufacturer’s instructions to clear personal content and network settings from the device. Flashing the application may leave stored data in place.
- **For public reports**, share only the version, anonymized steps and synthetic inputs. Keep raw USB logs, personal firmware, private model settings, certificates, recordings, knowledge bases, private IP addresses, account details and machine identifiers out of reports. Treat the device fingerprint as private too.
- **For public releases**, build from a fresh directory. Exclude `build-local`, `studio.h`, `setup.h`, extra experimental voice files, databases and the original private repository history. Keep any firmware containing a home server address for personal use only.

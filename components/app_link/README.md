# BabyBox · Studio connection

[Application guide](../../README.md) · [Network settings](../app_config/README.md) · [Chat and recognition](../../tools/studio/PROVIDERS.md) · [Playback](../app_media/README.md)

`app_link`

The device owns capture, playback, interruption, local action checks and the media cache.
Studio serves media, learning decks and optional recognition, chat and speech synthesis.

## Setup

Call `app_link_start()` once after NVS initialization. The startup task loads the saved station credentials through app_config, uses RAM-only Wi-Fi settings and enables SNTP. It creates a 32-byte random device key only if the key is missing. Enroll its SHA-256 fingerprint from a trusted USB log. A failed or corrupted read must never trigger replacement. Disable HTTP debug traces and protect the original USB logs.

### Choose a connection mode

| Build | Available features | Credential boundary |
| --- | --- | --- |
| Standard offline build without either local header | Touch, built-in lessons, experiments, local commands and saved recordings | No provider credentials required. The normal build ignores old provider keys. |
| `build-local/studio.h` with `STUDIO_AGENT` disabled | Paired family library, backup and learning sync | Use a private host, a trusted public certificate and the device pairing key. |
| `build-local/studio.h` with `#define STUDIO_AGENT 1` | Paired media and Studio conversation | Provider credentials stay on Studio. The board never retries a failed Studio turn through a direct cloud provider. |

The local Studio header supplies `STUDIO_HOST` (a private IPv4 address) and `STUDIO_CERT` (the public PEM certificate for the Studio endpoint). Reconfigure the build after changing the header. Keep local headers and deployment files outside version control. Studio builds start cache recovery even when station initialization fails. A network request requires a valid pairing key, IP address and clock.

**Advanced compatibility only.** An older installation may have provisioned credentials into the application NVS namespace `xt_voice` using `build-local/setup.h` and a short-lived HTTPS listener. This legacy path stores provider keys on unencrypted hardware. Omit the setup header in new installations. Before transferring a previously provisioned board, revoke the old credentials. Preserve Vibe Mode and user data during routine upgrades.

## Conversation

The paired board uses the following private HTTPS endpoints. [Configure Studio](../../tools/studio/PROVIDERS.md) to select local or hosted services before enabling conversations.

| Request | Body | Successful result |
| --- | --- | --- |
| `POST /partial` | Up to five seconds of 16 kHz mono S16LE PCM | Transcript for a preview or final utterance. An empty string means recognized silence. |
| `POST /agent` | Final transcript, dialogue session, volume, screen, current item, recording count, connectivity and uptime | One validated action or a short spoken answer |
| `POST /speak` | `text/plain`, 1–256 UTF-8 bytes, at most 60 characters | Headerless 16 kHz mono S16LE PCM, at most 20 seconds |

A background worker sends cumulative previews after 650 ms of speech, spaced at least 750 ms apart. Busy workers drop previews. Route changes and finalization invalidate late results. The complete utterance is transcribed separately on the same endpoint. Only a final result can enter the tool loop. An unavailable recognizer returns HTTP 503. A failure never selects a different provider.

Studio retains up to three recent exchanges for 90 seconds and offers only published media. Tool results can include item titles, state and requested preferences. Explicit preferences for color, food, animal, music and interests live in the media volume's `agent-memory.sqlite3`, scoped to the paired device. A disconnected turn cannot commit pending changes.

For an explicit video request, the play_video tool selects one matching video from the complete published snapshot. A single video search on an explicit playback request can also resolve the action directly. Exact titles and requested positions take precedence. List requests do not start playback.

The device accepts a bounded spoken response or a single allowed action. It checks volume (1–85), media type and ID, local message number and explicit recording intent. A connection failure (29) and unintelligible speech (28) are distinct from a real ambiguous match (21). Leaving the conversation invalidates the current dialogue and caption. The media worker reveals UTF-8 prefixes as PCM is read, initially estimating the rate and switching to the actual length when available.

Action 4 with a temporary ID in 0x60000000–0x7ffffffe means synthesized speech. The synthesizer publishes a read-only PCM prefix once it has 4,800 bytes (150 ms) buffered and has detected non-silent samples. Shorter answers may start on completion. One media reader plays the published samples while synthesis continues. The first PCM log measures processing from the start of the request, excluding microphone capture, speaker startup and acoustic delay. Replay expires after 60 seconds. The response budget is 13.5 seconds and the capture worker ignores late responses. Underlying SDK calls can take longer.

## Media and concurrency

The sync task polls HTTPS port 8844 for /sync when idle, normally every 60 seconds. It validates a complete snapshot of at most 256 enabled entries before publishing. A partial response leaves the old snapshot intact. Files are requested at /sync/<id>/<asset>. The mjpeg20 media header negotiates 20 fps. Both 10 and 20 fps remain readable. A missing cached clip can stream through /play/<id>. The media worker alone owns open, read and close. Every successful open must be closed, including after cancellation. PSRAM playback reads directly. NAND and HTTPS playback use a separate reader and a 384 KiB ring, falling back to 256 KiB or a synchronous reader under memory pressure. The worker joins the reader before closing or replacing the source. A new playback request interrupts an ongoing studio sync at the next read boundary. Incomplete downloads stay unpublished.

The TCP receive window holds sixteen 1,440-byte segments and the mailbox has two extra slots. Wi-Fi uses six static receive buffers and a matching block acknowledgement window. Only a live media request temporarily disables Wi-Fi power saving. Pausing restores the saved mode and continuing the same transfer disables power saving again. Opening failures, cancellation and completion release that request. Cached playback and background synchronization keep the original power mode.

The NAND producer reads 16 KiB blocks to match the file buffer. It primes 32 KiB or waits up to 80 ms for prefill. The HTTPS producer reads 4 KiB blocks and primes 160 KiB or waits up to 240 ms. The first read still needs enough bytes for its requested header. Each read has a total wait limit of 1.8 s. The `xiaote_prefetch` log identifies the source and reports prefill time, underruns, total additional wait and longest producer read. Compare these with the board's video publication and UI frame gaps for the same clip. Source close waits separately for a file or socket read already in progress.

The NAND adapter uses the BSP's existing 2 KiB logical pages. Dhara's estimate of usable pages can change after a journal rollover. Treat the current value as an access ceiling. Before VFS registration, read the first LittleFS metadata pair for bounded, nonzero length hints. The pinned parser validates the active commit, CRC and exact length through read-only callbacks. A zero on-disk count can cause division by zero inside the pinned parser's automatic detection path, so every mount uses an explicit positive count. Writes and erases are rejected, and the probe unmounts before VFS use. An invalid superblock, a block size other than 2 KiB, fewer than two blocks, a volume longer than the current driver limit or an I/O failure disables the NAND cache. A larger driver limit leaves the extra pages inaccessible. Both VFS registrations require the exact volume length. The app verifies Vibe directories, geometry and capacity before enabling writes. Never autoformat, resize, erase or use the camera example's raw page layout. The only application directory is /nand/xiaote. Complete snapshots and files are staged and renamed. Incomplete writes are excluded on restart. The file budget is at most 48 MiB or half the mounted volume, whichever is smaller, leaving at least 16 MiB or one quarter of the volume, whichever is larger. Read caches, metadata and alignment need additional headroom. The last requested file is preferred, followed by server order. The current reader pins its file. A notice of withdrawal takes effect on the next successful catalog sync. Offline playback uses the last saved policy.

At startup a low-priority helper opens the existing NAND cache while the sync task can publish one validated online catalog as soon as networking is ready. The `Directory ready` log marks publication. Streaming can start immediately. The sync task can warm one video in PSRAM immediately. It waits for the helper and idle playback before saving the catalog, checking disk copies or writing packages to NAND. An earlier disk snapshot can only be restored if no online catalog was published. This includes treating an empty online catalog as a valid withdrawal of all titles. If the helper cannot start, the sync task opens the cache itself.

The sync task is the only NAND writer after startup. It reuses the verified free space from mount because checking free space walks the entire volume while holding the LittleFS lock. Before each staged write it budgets 2 KiB per 1,984 payload bytes plus 16 KiB for metadata, with a further 512 KiB volume margin. Deletions and aborted downloads earn no immediate credit. Low estimates and failed writes trigger a fresh check when playback is idle. Unchanged catalogs skip both the write and its reservation.

Background sync fetches a catalog and previews. The client opts into photos with `X-Toy-Catalog: 2`. On a play request, the reader can stage the stream in PSRAM and publish it only after validating the complete packet sequence and the `X-Toy-Asset` version. A legacy response or memory pressure can require another, versioned fetch while idle. The sync task can persist the complete package in NAND, subject to the 48 MiB cap, available space and recent use. PSRAM is capped at 16 MiB. Large items can remain streaming-only. A new playback cancels a pending write at a chunk boundary. `media_prefer_stream` recommends HTTPS for a video available only on NAND when the published catalog is live and the device is online. The local copy remains available offline or if the stream cannot open.

For music, `app_link_open_music` reports the time already skipped at open. With a pinned PSRAM copy the reader walks packet headers and stops at a complete 50 or 100 ms boundary. The media worker skips any remaining PCM before writing to the speaker. NAND and HTTPS use the sequential reader, so continuing far into a long track can take longer.

The PSRAM cache does not survive reboot. The render task uses `app_link_movies(ids, capacity)` for a single snapshot of visible videos and `app_link_movie(current, delta)` for cyclic navigation. Both follow catalog order, showing only locally playable clips when the latest catalog is unavailable or Wi-Fi drops. The thumbnail worker uses `media_thumb_source` to copy the asset key, NAND availability and an optional PSRAM prefix under one short lock. It never borrows the playback cursor. Keep prefix requests limited to first-frame data and check that the asset key still matches before displaying a delayed result. Host tests use mocked peripherals and temporary directories. Run every `tests/run*.sh` in this component and check actual capacity, playback timing, reboot recovery and revocation separately on hardware.

The gallery worker prioritizes visible and adjacent pages and keeps at most twelve 224 × 224 RGB565 tiles. Each tile is keyed by the clip ID and the published asset version. It uses PSRAM, an independent read-only NAND handle or the versioned HTTPS preview. Older studios can supply a first frame via the sync path. Music and voice clips have local fallback covers. The worker yields to playback, checks cancellation between reads, and never advances the player cursor. A failed preview is eligible for retry after three seconds. The render task borrows one ready tile until the next lookup and copies it into the gallery canvas. The revision check covers ordering, withdrawn or replaced assets, and offline visibility.


### Idle power-off

The render task calls `app_link_begin_shutdown()` only after playback, recording and saving are idle. It returns false while the sync worker owns the cache, a NAND operation is in flight, a paired lesson result awaits an available local checkpoint or the final NAND flush fails. The caller can try again later. The worker also takes this gate during startup and while updating recording receipts. A successful shutdown reservation excludes new sync work and physical page transfers. Call `app_link_cancel_shutdown()` once if power remains on. An installation without a writable cache or a pairing key cannot checkpoint pending lesson answers locally.

## Recording backups

The sync worker backs up committed messages, including older ones, when the paired Studio is reachable. It checks one pending recording per idle tick. No live microphone buffers, assistant audio or chat samples enter this path. It sends mono 16 kHz signed little-endian PCM via authenticated HTTPS to `POST /recordings/<id>` with a 640,000-byte limit. The stable ID includes device identity, physical storage location and decoded audio. Duplicate requests preserve the parent's edits. Only an exact success receipt is checkpointed. An invalid checkpoint causes a retry. The parent gets a WAV marked private until explicitly enabled. The toy keeps the original regardless of network status.

The v2 receipt stores the paired owner digest and the stable ID of each recording. Older receipts are revalidated by uploading the same audio and ID. Studio checks the audio before associating a backup with its paired owner. The original row and parental edits survive the retry.

## Audio cards

A low-priority worker fetches duration, format, 48 waveform peaks and optional text from `/audio/<id>/<asset>` for published items and `/recordings/<id>/info` for the paired owner's recordings. The render thread can display the title or local waveform first. Video reads take priority. Requests with `X-Toy-Audio: 2` get a Boolean `done` field. A completed empty result means silence and is cached. While visible, pending previews retry every five seconds and then once a minute after six blank replies. Older four-field replies with empty text stop after six requests. Private transcripts never enter the general sync snapshot or assistant tools.

The preview task consults a bounded RAM index behind the twenty display slots. The sync task checkpoints only completed voice previews to `/nand/xiaote/voices.bin` through a checked temporary file. It restores the owner-bound index and backup receipts offline, and retries transient storage failures without replacing the old file with a partial snapshot. Local messages require the current physical record and its stable backup ID. Published voices require the current catalog asset and get their title from that catalog. The file has a 400 KiB limit and holds up to 1,280 previews. It is unencrypted like the underlying recordings. Foreground images and cards take precedence over warming up to eight recent local and four published voice previews.

## Learning progress

The render task calls `learning_deck(dst, capacity, &revision)` at the start of a round and `learning_result("鱼", helped, preview)` once on a correct answer. Both functions are in `include/learning_link.h` and require a single UI caller. They never access storage or the network. A zero-length deck leaves the revision untouched. Use the built-in lesson until the next round. A successful copy always includes the full current deck. The revision is local to this boot and changes only with the content.

The media sync task runs one learning network action per idle poll (normally every two seconds). A result contains a random 128-bit ID, the term, the hint and preview flags and Unix time in seconds, or zero before the clock is valid. Set `preview` only when the child saw the example before answering. A review starts with `preview=false`. Existing 40-byte snapshots read the zero-filled padding as false. Only HTTP 200 with the exact body `ok` acknowledges a result. A missing acknowledgment, including after a restart, retries the same ID without counting the answer twice. A complete HTTP 400 or 409 response quarantines that one answer. The worker keeps the most recent 16 rejections in the same owner-bound snapshot, outside the 512 pending slots. It logs only the status and continues with the next answer. Other HTTP failures (including 401, 403, 404, 429 and 5xx), network errors, or failed NAND writes wait 15 idle polls before retrying. The worker can refresh the deck during an upload retry delay.

The paired `/learn/deck` refreshes at startup, after queued results have drained, every 30 minutes for same-day reviews, and at the next Beijing calendar day. Failed downloads wait 60 idle polls. An invalid download leaves the previous compatible deck intact.

BabyBox accepts only the `XDL2` lesson cache. The earlier `XDL1` cache may contain legacy speech, so the device uses its built-in course until the next successful refresh. The result snapshot and wire format are unchanged. Update Studio's voice bank and the device content pack together because the wire format does not identify the voice.

A true result return means the 32-entry RAM input queue accepted the answer. The worker moves answers to a 512-entry outbox and checkpoints them at the next idle opportunity. Backpressure returns false without dropping older entries. Loss of power before the checkpoint can lose RAM-only entries, especially during mount, heavy playback or a storage error. Without an existing pairing key, answers stay in the input queue. When pairing is available but NAND is unavailable the worker can still send over HTTPS. Two separate, unencrypted, owner-bound snapshots under `/nand/xiaote/` use the existing space reservation, checksum verification, flush and atomic rename. `results.bin` contains pending answers and bounded quarantined records. `lessons.bin` contains the last validated deck. A temporary read failure delays replacement of pending answers.

A deck uses magic `HZ01`, a little-endian 32-bit item count (3 to 12), then one record per distinct term. Each 16-byte field starts with 1 to 4 UTF-8 Hanzi and a zero terminator. Byte 15 is 0 for introduction or 1 for review. Little-endian 32-bit stroke and sound lengths precede both payloads. Each character has a stroke count followed by one point count and byte-coordinate pairs per stroke. Audio is 8 kHz mono μ-law. A complete deck is at most 512 KiB. The UI uses a private snapshot throughout the round.

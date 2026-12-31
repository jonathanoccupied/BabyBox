# BabyBox · Playback and recordings

[Application guide](../../README.md) · [Interface](../app_hello/README.md) · [Voice input](../app_speech/README.md) · [Studio connection](../app_link/README.md)

`app_media`

`app_media` is the device-only owner of the ES8311 speaker, JPEG decoder and local voice messages. It depends on the board BSP, esp_codec_dev, esp_driver_jpeg, esp_partition and FreeRTOS. The optional NAND archive uses the already mounted LittleFS volume through POSIX file operations. The component owns no UI or network client.

## Lifetime and threads

Optionally register `app_media_set_reference(reference)` before startup. The worker calls this nonblocking observer just before each speaker write, including drain silence. Each borrowed block holds 1–400 mono samples at 16 kHz and is valid only for this call. A failed codec write can still have delivered its reference. The observer cannot be replaced after successful startup.

Call `app_media_start_exchange(event, exchange)` once from the startup task before opening the microphone. A client that borrows the decoder output instead can use `app_media_start(event, frame)` for the same service. The BSP shares the I²S data interface between microphone and speaker. Opening the speaker is synchronous and sets the codec volume to 80. The worker discovers storage after startup and opens the JPEG engine lazily. A missing message partition or JPEG allocation failure leaves audio playback available. A failed speaker startup returns an error and releases any created task resources. The successful service, callback functions and any mapped media handed to it must live until reboot.

The controller is the sole command producer. It may call `app_media_play`, `app_media_stream`, `app_media_stream_audio`, `app_media_stream_music`, `app_media_play_music`, `app_media_speak`, `app_media_pause`, `app_media_stop`, `app_media_record`, `app_media_finish`, `app_media_finish_on_wake` and `app_media_message` from task context. The latest pending selection replaces earlier selections. Commands are checked between 25 ms audio blocks. Already queued I²S samples can still be audible briefly. Pause keeps the cursor. Stop cancels playback or capture without committing. A flash commit already started runs to completion. Tokens are chosen by the controller, which must ignore obsolete callbacks.

Only the mic task calls `app_media_pcm` with signed mono 16 kHz samples. This callback never waits on a lock. The worker owns local recording commits and playback. A separate storage mutex serializes commits, playback loads and background export. The microphone never needs this mutex. Input and worker tasks share the recording buffer only while protected by a mutex. After marking capture closed the worker exclusively owns the buffer again. A paused player never holds this mutex. Callbacks should enqueue events, not block or touch UI state. No API is ISR-safe.

## Playback

`app_media_set_volume(level)` accepts 1–85 after startup and returns immediately. The media task applies the latest pending request to the ES8311 between operations, even while playback is paused or idle. A pending volume request never replaces a player command or cancels a completion event. `app_media_volume()` reports the last level confirmed by the codec, or the default 80 before startup. On a codec error the worker logs the failure and retains the previous level. Volume resets to 80 on reboot.

`app_media_position_ms(token)` is a nonblocking snapshot for the current selection. It counts complete samples accepted by the codec at 16 kHz, excluding the 100 ms silence drain. This can lead what the listener hears by the hardware buffer depth. Pause holds the value, completion retains the final position, and a new selection or stop resets it, even for replay with the same token. Unrelated tokens return zero.

Pass an immutable buffer and its byte count to `app_media_play(bytes, count, video, token)`. A false result means the request was rejected. True means it was submitted, with later failures reported via the event callback.

- Audio is headerless signed little-endian 16-bit PCM at 16 kHz, one channel.
- Each video packet contains a 32-bit little-endian header, signed mono PCM, then a baseline JPEG with SOI and EOI. Bits 0–30 hold the JPEG length, up to 196608 bytes. With bit 31 clear, the original 10 fps format carries 3200 PCM bytes (100 ms). With bit 31 set, the 20 fps format carries 1600 PCM bytes (50 ms). The worker checks the rate on each packet, so rates can change at frame boundaries. Packets contain no padding. Audio streams can use a black JPEG for each packet.
- Native video is 480×480. Legacy 320×240 frames retain columns 40–279 and all 240 rows. Each retained pixel becomes a 2×2 block by nearest-neighbor expansion. The worker expands in place and converts the decoder's wire order to native RGB565. The borrowing callback only has access to the image until it returns.
- Audio writes pace both formats. Each stream ends with 100 ms of quiet output for I²S drainage. `APP_MEDIA_DONE` indicates the worker completed the stream. `APP_MEDIA_ERROR` reports decode, codec, storage or capacity failure.

### Music resume

Use `app_media_play_music(data, length, token, start_ms)` for built-in mono PCM and `app_media_stream_music(clip, token, start_ms, open, read, close)` for a packet stream. Both round the requested position down to a 25 ms speaker block. A built-in request at or beyond the end of the buffer returns false.

The worker calls `open(clip, start_ms, &skipped_ms)` with the aligned position. On success, report the exact time covered by complete packets before the first returned packet. This must be a multiple of 50 ms at or before the requested position. Returning zero supports a source that opens at the beginning. The worker validates skipped packets, checks for cancellation between reads, and discards the remaining prefix including any partial packet without sending it to the speaker or reference observer. Reaching EOF before any playable PCM remains reports `APP_MEDIA_ERROR`.

When the worker selects a song, `app_media_position_ms(token)` starts at the aligned offset. Playback failure preserves this position plus successfully submitted samples until another selection or stop. The controller owns bookmarks and clears them on normal completion or explicit replay.

### Frame exchange

The board uses `app_media_alloc_frame()` for all renderer and mailbox slots. These 460,800-byte RGB565 allocations satisfy the same cache-line, DMA and PSRAM requirements as the JPEG output. The decoder owns its output exclusively through decode and conversion. On success the callback exchanges that slot with the pending slot under a mutex. The UI can take the pending slot by handing back its own reusable slot. A newer decoded frame can supersede an untaken one. A failed decode or stale token leaves the visible image untouched. One optional extra UI slot holds the old image for a slide. No full-frame copies are needed for these two ownership changes. The canvas still draws into GSP's own surface.

The `video` log reports cumulative counters every 100 decoded frames and on completion. `first_ms` measures selection to first publication. `max_gap_ms` tracks publication gaps and `ui_gap_ms` tracks gaps between UI acquisitions. `overwritten` counts superseded pending frames. The UI counter `displayed` measures acquisitions before panel transfer. Use a continuous run without pausing for timing comparisons. For at least two frames, compute publication rate as `1000 * (received - 1) / span_ms`.

At movie close, the media worker logs `video frames=` once. `queued_ms` includes waiting for the previous source to close. `open_ms` measures opening the source and `first_ms` runs from the media request to the first frame callback returning. `read_ms` is cumulative time spent in transport reads. `max_read_ms`, `max_decode_ms`, `max_publish_ms` and `max_write_ms` measure the slowest individual read, JPEG decode including lock and conversion, frame callback and codec write. These wall times include any preemption. Compare them with prefetch underruns and UI acquisition timing to locate long gaps.

## Streamed video

Register the optional `app_media_set_stream_pause` observer before startup. Only the media worker calls it, on a pause or resume of an open stream with an active read callback. Replacing a paused source closes it directly. The controller publishes each new selection and its initial pause bit in one atomic word. An older stream ignores the new selection's pause state even when the queue wait just timed out.

Pass `app_media_stream(clip, token, open, read, close)` the clip identifier and three application-lifetime functions. The command queues a request and never calls transport code on the caller. The worker closes any previous stream before opening the next one. A failed open must release its own temporary resources. Each successful open gets one close on completion, cancellation, switch or error.

For songs and recorded messages, `app_media_stream_audio` validates packet boundaries and JPEG markers, then only processes the PCM. Placeholder images never enter the hardware decoder.

The worker reads the same video format as local playback. Each read receives a writable buffer and a bound of 1 to 4096 bytes. Return the byte count, zero for EOF or a negative error. Empty streams, partial final packets, oversized responses and invalid frames fail playback. Pause keeps the current connection and partially read frame. Commands are checked between reads, so the transport must enforce a timeout on its own calls. A server may also expire a paused connection.

Only one 199,812-byte compressed packet buffer is needed in PSRAM, regardless of video duration. It fits the largest 10 fps packet and leaves 1600 bytes unused for a maximum-size 20 fps packet of 198,212 bytes. The worker shares the 196608-byte JPEG input, 460800-byte RGB565 output and audio buffers with local playback. Its 16 KiB stack stays in internal RAM because this same task can erase or write message flash.

## Spoken replies

In Studio mode, the [connection worker](../app_link/README.md#conversation) obtains audio from `POST /speak`. The media worker receives only the PCM stream. A local speech engine and a hosted engine use the same playback format. Fixed cues come from the installed offline content pack.

Use `app_media_speak(clip, token, open, read, close)` for headerless 16 kHz mono signed little-endian PCM. It uses the same worker, pause, cancellation and close contract as streamed video. Each read receives up to 800 bytes and must return an even byte count. An empty stream is an error. Playback bypasses JPEG buffers, sends reference samples before each speaker write and drains the same 100 ms of silence. Replay opens the source again.

## Messages

After the spoken cue, issue `app_media_record(token)` and route only the microphone to `app_media_pcm(samples, count)`. Manual completion or `APP_MEDIA_FINISH_REQUEST` should mute that route and issue `app_media_finish()`. For a wake-word stop, mute the route and issue `app_media_finish_on_wake()`. This removes the final 16000 samples and requires 120 ms of qualifying speech before that cutoff. The normal silence trim may shorten the result further. The finish request comes from the microphone task after 20 seconds or 1.7 seconds of silence following speech. A minimum 120 ms above a mean absolute sample level of 280 in 10 ms windows filters empty captures. These thresholds require on-device listening tests. The app receives `APP_MEDIA_EMPTY` for no speech or `APP_MEDIA_SAVED` after verification. Use `app_media_message(0, token)` to replay the newest recording and `app_media_message_count()` to bound older selections.

The unencrypted, application-owned `messages` partition must be data subtype 0x43 and exactly 2 MiB. The firmware never formats the NAND volume or modifies other Vibe Mode files. Do not include this partition in firmware update data images. Messages are stored in plaintext locally. At 16 kHz G.711 μ-law, a 20-second message uses at most 320,000 payload bytes. The partition holds six full-length messages or more shorter messages. Each occupies whole 4 KiB sectors. The service never auto-deletes an older committed recording to make room. The partition is the oldest segment of the recording history. If fewer than 79 pages remain, the next full-length recording would not fit. From then on, even short recordings use the NAND archive. Rebooting before the archive becomes available cannot insert a new recording ahead of an existing NAND entry. A full store or missing archive at that point reports a storage error.

The worker appends payload first and commits a 16-byte header last. Little-endian fields are the four-byte signature `DDM1`, payload length, complemented length and FNV-1a checksum. On startup the worker indexes only entries whose header and payload pass validation. A bad checksum hides that entry. A hardware read error during scanning disables appends for that boot while verified messages remain playable. The worker verifies payload before committing, reads back the header before publishing the index and rechecks payload on playback. Failed header verification invalidates only the new record’s first sector.

### Append-only NAND archive and export

The volume owner calls `app_media_message_set_budget(bytes)` after a successful space check, excluding the same grant from its cache budget. It calls `app_media_message_mount()` once the existing NAND volume is verified. Mounting builds a private index of committed files, sorted by serial number, before publishing the count. No network connection is required for recording.

The fixed directory `/nand/xiaote-recordings` is separate from the disposable media cache. The media worker is its sole writer. Each recording uses the same DDM1 encoding as the partition. A new exclusive stage is synced, closed and compared with the recorded bytes before an atomic rename to a new name. A reboot skips incomplete stages and never reuses their names. The app never prunes committed recordings or abandoned stages. File integrity is checked again at playback and export. A damaged file retains its ordinal and returns an error. A maximum of 1024 recordings is supported across both stores. Space checks reserve an entire 20-second recording, LittleFS page and metadata overhead, and an allowance for a write overlapping a space check.

For a gallery snapshot, call `app_media_message_play_ordinal(ordinal, token)` with the oldest-first selection calculated when the tile was displayed. A delayed mount cannot retarget this command. For backup receipts, `app_media_message_identity(ordinal)` returns the NOR starting page plus one, or the NAND serial with bit 31 set. Zero means unavailable. If a damaged old partition entry drops out of the playable list after a reboot, later recordings keep the same identities even as their ordinals change.

The backup worker checks `app_media_messages_ready()` for a reliable partition index. The count may grow when NAND becomes available. It calls `app_media_message_export(ordinal, dst, capacity)` oldest first, beginning with zero. Supply room for 320000 mono signed 16 kHz samples. The return value is the number of decoded samples, or zero on a missing ordinal, failed validation, unavailable mapping or insufficient capacity. Do not acknowledge failed reads. Recheck the count after a delayed mount and after appends. Export reads the partition through an application-lifetime mapping and expands in place in caller-owned memory. It cannot overwrite playback or microphone input. Only committed local recordings are exported. Prompts, AI turns, previews and cloud streams are excluded.

### Recording cards

`app_media_message_info(ordinal, &duration_ms, peaks)` reads only the in-memory card index. Ordinal zero is the oldest recording. Each of the 48 bins contains the decoded absolute peak of an equal-duration interval, scaled to 0–255 using the G.711 µ-law maximum of 32124. Duration is rounded up to a whole millisecond. The optional 52 KiB PSRAM index is populated during save, verified export or playback. On a cache miss, the UI schedules a lookup without waiting and should retry on a later frame. The media worker borrows its recording buffer only while idle. It checks the mailbox between 4 KiB NAND blocks and yields to playback. Damaged cards stay unavailable until a successful explicit read or reboot. No extra boot scan is required.

## Tests

From `components/app_media`, run `sh tests/run.sh` on macOS with Xcode command line tools. It compiles the portable parser and store plus the real worker and JPEG wrapper using a test double for ESP/FreeRTOS calls. It checks frame boundaries, all output pixels for both frame sizes and black frames, speaker references, wake-word trimming, clipping, end detection, power loss, capacity, corrupt reads, pause, stop, callback ordering, message replay, fragmented streams, truncated EOF, maximum packet size and source switching under AddressSanitizer and UndefinedBehaviorSanitizer.

The recording tests cover concurrent export and append, a delayed NAND mount, a second process simulating reboot, stale stages, name collisions, corrupted content, capacity refusal and replay in reverse chronological order.

The 20 fps test checks 20 frames against 16000 ordered PCM samples and 1600 trailing zero samples. It also switches frame rates within a stream and cancels transfers partway through a packet. Physical frame timing, audio, JPEG color fidelity and persistence across a device reboot require board validation.

`app_media_photo` decodes the first validated packet and copies a complete native 480 × 480 RGB565 image into the caller's 460800-byte buffer. It runs on a background worker and leaves the output unchanged if validation fails or the decoder is busy. Gallery thumbnails use the same validated packet parser, JPEG dimensions and color conversion as playback. The preview worker tries the decoder mutex once. The movie worker acquires it for each decode. Preview engine creation, decode and teardown finish before the next playback decode, and resizing runs outside the mutex.

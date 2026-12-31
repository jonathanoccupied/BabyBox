# BabyBox · Interface and activities

[Application guide](../../README.md) · [Display](../app_display/README.md) · [Playback](../app_media/README.md) · [Studio connection](../app_link/README.md)

`app_hello`

This controller runs on both ESP32-S31 and the native GSP host. `scene.c` computes a new toy state from a touch, speech or completion event. The home page uses four pictograms around the bear. The music and voice lists use the same Chinese font as the dialogue captions. Rounded panel corners are excluded from hit testing. A tap requires press and release on the same action. A 115 ms debounce protects navigation, and recording cannot be completed manually in its first 650 ms.

`app_hello_create` borrows a live UI and claims its pointer observer, two canvases and a 20 ms timer. Run once. A partial registration error may still hold references to the returned controller. Quiesce GSP before `app_hello_destroy` on the host. Board services live until reset. The render task alone owns the state and front buffers.

`board.c` handles the read-only library, speaker, speech tasks and one pending video frame. The render task polls a nonblocking input queue. Media events carry a playback token and speech events carry a separate route number. The board rejects events from previous speech routes. It enables local wake detection only while the home screen is visible, including during background audio. The controller also drops queued wake events on other pages. Command uploads and message recording are mutually exclusive. The image canvas copies a stable RGB565 frame, never the working JPEG buffer.

## Navigation

Tap the television for videos, the headphones for music or the book for reading. Swipe left from home or tap the waveform at the right edge for messages. Opening a list leaves playback unchanged. Local tracks depend on the installed content pack. A fresh installation can have an empty music library. The lower-right button and the spoken record command open the recorder with the microphone muted. Only a tap on the central microphone starts capture and its 20-second timer. Tap the microphone again or the stop button to save and replay the message.

Swipe left to cycle through videos, music, photos and messages, or right to reverse the order. Swipe up or down to turn pages. A right swipe starting within 32 px of the left edge returns home, including from an empty list. A 4 px indicator shows the current category and position. Videos and photos use four 224 × 224 thumbnails. Music and messages use four full-width rows.

Tap a thumbnail to open a full-screen video or photo. Tap the image to reveal the upper-left back arrow. The arrow restores the original list and page, even after moving to another video or photo. A still remains visible until the child navigates away. It has no central playback control. The back arrow in the recorder returns to the conversation if a spoken command opened the recorder, or home if the child used the record button.

## Settings and wake

A press of the orange AI button posts one atomic flag. Only the GSP task consumes it. Settings borrow the movie canvas and suspend wake detection. On exit the microphone route is renewed. Experiments and reading retain their current screen. The controller lets any recording finish and save before opening settings. A video returns to home, while eligible background music can continue. Wi-Fi confirmation enters the retained system setup UI. This app only reads the station address state.

Open settings with the orange AI button. Tap **自动息屏** to cycle through 30 seconds, 1 minute, 3 minutes and off. The default is 1 minute. Saved preferences take precedence. Choosing off disables both automatic blanking and automatic shutdown. The first touch wakes the AMOLED and restores the selected brightness. Lift your finger before tapping a control.

An idle device shuts down after 10 minutes with the screen off and the battery discharging. Use the power button to start it again. Videos, recording, voice commands and prompts keep the screen awake. Music and message playback may continue with the screen off. Playback, charging, active Iris sessions and uncertain power readings reset the shutdown timer. Before requesting power-off, BabyBox checks for pending storage operations and flushes the mounted NAND. See [storage guards](../app_link/README.md#idle-power-off).

The display stays initialized with brightness zero during screen-off. NVS key `xt_prefs/prefs_v1` stores speaker level (1–85), brightness (20–100) and timeout (0, 30, 60 or 180 seconds). A slider previews changes while dragging and commits on release.

## Physics lab

Tap the flask or swipe right from home. Back returns to the experiment picker and then home. The same GSP canvas and C code run on the board and simulator. The controller owns one lab state and routes complete contacts to it before checking media swipes. The lab consumes the speaker while active, disables the microphone and never writes to the reading outbox.

The simulation uses 10 ms steps, with at most 100 ms catch-up. Each theme has three-stage groups. Touch the title to pick a stage or the lightbulb for a prompt. Yellow retries the current layout. Green advances without awarding a skipped task. The mixed route alternates themes at the same difficulty. A new visit rotates the layout seed. Some games share mirrored layouts.

| Theme | Stages | Progression |
| --- | --- | --- |
| Ball | 30 | Ramps, two-axis steering, projectiles, wind and frictionless sliding with two to ten moves |
| Water | 30 | Buoyancy, cargo, connected pools with different cross sections, stopping in currents |
| Balance | 30 | Levers, moving fulcrums, gears, clutches and centre of mass at every tower joint |
| Light | 30 | Shadows, additive mixing, filters, pinhole images, eclipses and mirrors |
| Engineering | 15 | Series and parallel circuits, pipes, sequential programs, magnetic poles and patterns |

A bitmap per theme in the application's `xt_labs` namespace records completed levels. It never contains names, motion samples or reading data. A failed write stays in memory and retries on the next visit. The simulator retains session progress. Run `sh tests/run_worlds.sh` for touch solutions across six seeds, plus `sh tests/run.sh`, `sh tests/run_lab.sh`, `sh tests/run_lab_paint.sh`, `sh tests/run_lab_audio.sh` and `sh tests/run_board_settings.sh` for integration and adapters.

Tilt is relative to the first ten samples after the BMI270 starts. A complementary filter combines angular velocity and acceleration. Pitch, roll, turn and gentle acceleration changes drive the games. The BMM150 supplies relative heading for gear alignment only. Each experiment accepts touch with no IMU. The sensor stops at the picker, while asleep or while in settings. A sustained tilt alone does not defeat the idle timeout.

The flask image belongs to the home container. Append scene nodes carefully since GSP parent references are numeric. See [the lab pack](../../tools/lab/README.md) for voice generation. Verify both the lab and other screens after changing the shared scene or media library.

## Reading

The controller owns one lesson per boot. The built-in starter works without a Studio account or a network request. Each round copies a fresh deck at entry and retains the same answer positions after a missed attempt. The board and native host share decoding, touch handling, the RGB565 canvas, pen animation and speech cues. Use a system update to install matching firmware, UI and [reading assets](../../tools/reading/README.md). The [device worker](../app_link/README.md) owns the paired outbox and deck cache.

The host uses the built-in starter unless `BABYBOX_SIM_DECK` points to a test HZ01 file. To inspect results, set `BABYBOX_SIM_ANSWERS` to a writable TSV path before starting the simulator. Each row contains a term, a hint flag and a preview flag. Neither fixture accesses a real family account.

## Music and messages

Tap anywhere inside a music or message card to start playback. The icon, title or transcript, duration, format, waveform, progress bar and card background all share one target. Tap the same card to pause, resume or replay a finished item. The selected card changes color.

Press and release on the same card. The gaps, empty corners outside the rounded surface and page indicator are inactive. A swipe cancels the tap, even if the finger drifts back to the starting point. A touch that begins during a page transition or a cancelled back gesture must end before the list accepts another tap. If a background sync changes the directory during a tap, the controller checks that the same audio ID still occupies the selected row.

`audio_rows.c` reads the playback position by token every 100 ms while the list is visible. Only rows with a changed display are redrawn. Music rows show the title, duration, format and a progress bar. Voice rows show the duration and 48 peaks from the recording, with the played portion highlighted. A flat line stands in until the peaks arrive.

Local recordings appear newest first, followed by messages published by the paired Studio. The list excludes built-in examples. The transcript preview falls back to 本机留言 and the recording number for local messages, or the title for a Studio message. If both the Studio title and transcript are empty, the row shows 等待转写. `port_audio` can return partial metadata. The controller retries incomplete entries after at least 350 ms while the row remains visible. File access, network requests and waveform analysis run outside the render task.

The controller represents the local prefix with a count, so 1,024 saved messages consume no cloud ID slots. Local IDs `0x80000001` through `0x80000400` encode the recording number, starting at 1 for the oldest recording. The device checks that number against the current saved count and invokes `app_media_message_play_ordinal` with the zero-based ordinal. A change in the count cancels a pending selection. Local playback works offline.

List audio continues while the child returns home, browses another category or views a full-screen photo. Reopening its list from home locates the playing item. A video, recording or conversation takes over the speaker. At the end of a song the controller requests the next visible song in catalog order. It stops after the last song. A voice clip plays once. Completion preserves a drag in progress, including a partially revealed home screen.

`music_resume.c` keeps the last 16 interrupted songs in RAM for the current boot. A change of playback token snapshots the last submitted audio position before the new source takes over. A catalog song needs both the same ID and the same asset version. Bundled PCM uses the track index. Returning to music reveals the interrupted card with its play button and progress. Tap the card to continue. Completion clears the position. Explicit replay and automatic advancement start at zero.

## Gallery and video rendering

The render task reads up to 256 visible IDs in studio order. For videos and photos it checks the directory revision every 240 ms when idle and retries missing thumbnails every 80 ms. The two nearest pages are requested only after the visible tiles, using low-priority, nonblocking preloads. A press immediately colors the rim gold. A drag cancels selection. A changed directory revision also cancels a pending video or photo tap. Vertical dragging draws the adjacent page in the spare video buffer at the current finger offset. Horizontal gestures use the same buffer and a second catalog snapshot. The direction locks after the initial motion so a diagonal drag cannot trigger both gestures. After release, the remainder settles over 90–200 ms, returning to the initial page below the 60 px threshold. The renderer exchanges the two buffer pointers on commit. A single-buffer device changes pages immediately on release.

GSP moves the incoming and outgoing page groups together for 240 ms. Returning home reverses the direction. Voice and media events continue during navigation. In full-screen video, touching the center pauses immediately. A tap elsewhere shows the controls for 1.55 seconds. They stay visible while paused.

In full screen, swipe up for the next video or photo and down for the previous one. A swipe requires 60 px of vertical travel and at least 1.5 times as much vertical as horizontal movement. Moving more than 18 px cancels the tap even if the finger returns to the starting point. A short drag settles back in 160 ms.

`port_item(VIDEO,0,0)` selects the first available video. A swipe looks up `port_item(kind,current,+1)` or `port_item(kind,current,-1)` and plays the selected stream directly. After release, the old frame coasts for up to 180 ms, stopping at one third of the screen. When a new frame becomes available it slides in from the current position. The decoder, pending slot and canvas exchange RGB565 buffers by ownership under a mutex. Full-width, contiguous canvas tiles copy consecutive rows in a single operation. Going back cancels the pending selection. The optional second RGB565 buffer takes 460,800 bytes. If allocation fails, the first valid frame replaces the old one without the 220 ms vertical slide.

During background audio, `port_photo` requests the selected 480 × 480 frame from the image worker. A pending request returns immediately. Once ready, the controller copies the frame into the display buffer and stops polling. This path leaves the audio worker and its token intact.

## Voice animation

On the home screen, say “小特小特” or “你好小特”, tap the bear or hold it for 450 ms. Wait for the greeting before asking a question. During a conversation, tap or hold the full-screen bear to interrupt. The microphone still accepts commands and follow-ups in listening mode. Other pages use touch, so the wake phrase cannot interrupt a video or recording. The upper-left back arrow leaves the conversation. A press on the arrow or bear remains valid if a prompt or reply finishes while the finger is down and the target stays on screen. Drags and page changes cancel the press until release.

`toy_page` selects the visible page independently of the active audio player. The controller retains the clip, pause state and completion token when the player moves into the background.

| Phase | Appearance | Frame selection |
| --- | --- | --- |
| Speaking | Peach background, moving mouth and voice waves | Frames 0–5 follow smoothed speaker level. Frames 6–7 blink. |
| Listening | Mint background, paw by ear | Frames 8–15 rock gently while the microphone accepts a command. Frames 16–17 blink. |
| Thinking | Lavender background, paw under chin | Frames 18–23 play back and forth while `port_thinking()` is true during a command. |

Frames 24–31 connect speaking to listening, 32–39 connect listening to thinking, and 40–47 return to speaking. A change of target can reverse the motion from the last displayed step. Each intermediate frame normally lasts 40 ms. Once synthesis starts for the active voice request, the bear lowers its paw before playback and keeps its mouth closed until the speaker receives samples.

The controller starts warming the neutral pose before library sync. With six buffers it can prepare all six mouth shapes, prioritizing the 0, 2, 4, 5 sequence. The worker predicts up to three steps along a pose transition. The render task requests a new 480 × 480 RGB565 frame only when the target changes or decoding needs a retry. `port_bear` lends the current image until the next successful request. A missed frame in the same phase leaves that image visible. During a change of pose, the prior image stays visible for up to 100 ms while the new pose decodes. Further changes cannot extend that deadline. A static picture represents the current phase if the deadline expires or no prior image exists. Ordinary recordings and music keep their playback controls.

## Spoken follow-ups

Paired builds use the [Studio conversation endpoints](../app_link/README.md#conversation). Studio chooses recognition, model and synthesis independently. A script-driven simulator turn tests animation and state changes only.

The on-device assistant issues a new spoken answer as `LISTEN` (4) with a temporary clip ID from `0x60000000` through `0x7ffffffe`, inclusive. The toy skips the message introduction. After natural completion the bear raises its paw, the playback token advances and the microphone switches directly to `COMMAND` without a spoken prompt. The child can ask another question, tap the bear or go home. Tapping the bear during playback pauses the answer and accepts a new command. A quiet timeout, a home command, or completion of the sixth consecutive answer returns to the home screen.

Pausing a spoken answer shows the central play button. Resuming brings the bear back. A spoken repeat plays the last answer once and returns home on completion. The last reply ID is kept in the follow-up screen only to support replay. Starting other media or leaving the conversation clears the counter.

While the bear is listening, silence (12) and an empty recognition result (28) end the conversation immediately and quietly. This also applies after a follow-up question or a tap that interrupts an answer. The bundled `empty` cue is reserved for an empty voice recording.

Ambiguous matches (21) play `clarify`. Service errors (29), failed synthesized replies and a stalled command play `missing`. After the first such failure the microphone opens for one retry, even if the local cue fails to play. A second consecutive failure plays its cue and returns home. A fresh wake or a successfully completed answer allows a new retry.

Voice commands can open videos (22), music (24), messages (25) or photos (26), show a specified photo (23) and play a local recording (4). A volume command (27) accepts a level from 1 through 85. During conversation, a short local greeting invites the child to continue. The device reports the active screen and clip and hides temporary reply IDs.

The speaker worker drains 100 ms of silence before reporting completion. Online recognition allows up to five seconds of input and discards the initial 200 ms of DMA residue, reduced to 125 ms after verified silence. Silence ends the turn without uploading audio. Offline command recognition has an eight-second window. The UI watchdog allows 19.5 seconds for a stalled command and 36 seconds including capture while the assistant is thinking or preparing speech. Run `sh tests/run.sh` from the project root to check turn limits, interruption, replay, ordinary media and stale callbacks.

### Live captions

The bear canvas displays the latest two lines below the mouth. The bear is called 小特 (Xiǎotè). A mint 你： marks the child's words and a peach 小特： marks the reply. Local conversation prompts use the matching text from `tools/studio/prompts.py`. The UI samples the current UTF-8 snapshot every 40 ms and resolves glyphs only when the speaker, prompt or text revision changes. Leaving the conversation clears the overlay.

`captions/zh24.bin` is a read-only library entry (kind 5, name `zh24`). It contains a BX24 header, a little-endian 32-bit glyph count, sorted 16-bit code points each followed by a 24 × 24 bitmap with two-bit coverage, and the original SIL Open Font License. The atlas covers GB2312 Chinese characters, printable ASCII and common punctuation. Unsupported characters use □. A library without the entry lacks both captions and audio row labels. To regenerate the asset from the pinned LVGL Source Han Sans SC font, install Pillow and run `python3 components/app_hello/captions/make_font.py` in the application directory with managed components present.

`host/platform_pc.c` provides seven test patterns per media type for the native simulator. Set `BABYBOX_PREVIEW` to a raw 480 × 480 RGB565 file to replace the first one. These previews exist only on the host. With the simulator running in its default mode, run `python3 tests/touch.py --url http://127.0.0.1:3222/` from the project root. This checks the gallery, back navigation, swipes, in-place audio playback, photos during music, recording and replay. The simulator uses synthetic waveforms and playback timing. The simulator cannot validate acoustic input, storage or the hardware JPEG decoder. See the [project guide](../../README.md) for tests.

For the voice animation check, start a fresh simulator with `BABYBOX_SIM_CHAT=1` and run `python3 tests/touch.py --chat --out build-tests/bear-chat`. It captures two scripted replies, checks the three background colors and mouth movement, follows both speakers' growing captions, and verifies that captions clear during silence before the return home. Supply `--url` if the simulator uses a different port.

To check the native animation against a speech envelope, also set `BABYBOX_SIM_LEVELS` to a local file with three rows for the greeting and the two replies. Each row starts with the number of 25 ms bins (1–800), listening time in ms (0–5000), and thinking time in ms (0–30000), followed by one integer amplitude (0–100) per bin. The final listening timeout is fixed. The host models the last 420 ms of thinking as synthesis. This fixture contains no audio and is excluded from device builds.

### Measuring gallery work on the host

The spare video buffer retains the previous rendered page until another page or catalog revision replaces it. A return swipe can reuse the page, including after a cancelled drag. Full-width RGB565 updates during vertical slides copy up to three contiguous regions. Horizontal slides split each scanline at the moving seam. The partial-width path supports GSP's clipped tiles.

Run the host microbenchmark from the application directory after `sh tests/run.sh`.

```sh
d=components/app_hello
cc -std=c11 -O2 -Wall -Wextra -Werror -Itests/ui_stub -I"$d/include" -I"$d" \
  tests/bench_gallery.c "$d/scene.c" "$d/app_hello.c" "$d/gallery.c" "$d/audio_rows.c" "$d/music_resume.c" "$d/captions/caption.c" \
  -o build-tests/bench_gallery
build-tests/bench_gallery
```

For each axis it alternates between two full pages for 32 warm-ups and 800 measured swipes. Each swipe includes a synthetic gesture, 11 simulated 20 ms ticks, and 11 full 480 × 480 canvas draws. The reported nanoseconds measure wall time spent running those callbacks with test thumbnails. The host does not sleep between ticks. Network activity, thumbnail decoding, compositor work outside the callback, display transfer and physical input latency require device measurements.

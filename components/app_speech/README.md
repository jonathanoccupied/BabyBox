# BabyBox · Voice input and wake detection

**English** · [简体中文](README.zh-CN.md)

[Application guide](../../README.md) · [Pairing and networking](../app_link/README.md) · [Chat and recognition](../../tools/studio/PROVIDERS.md) · [Playback and recordings](../app_media/README.md)

`app_speech` has exclusive access to the onboard ES8311 microphone. Both Mandarin wake phrases work only on the home screen. ESP-SR 2.6.2 uses the dedicated WakeNet9 model `wn9_xiaotexiaote_tts2` for **小特小特** (*Xiǎotè Xiǎotè*). Mandarin MultiNet7 (`mn7_cn`) recognizes **你好小特** (*Nǐ hǎo Xiǎotè*) and can also detect the repeated name. The device processes wake audio and phonetic sequences locally without saving or uploading them. Other fixed commands require command mode.

Alongside vocabulary matches, the device checks for a complete phonetic sequence that stays stable for 160 ms. A single 小特 is insufficient. Leaving the home screen clears the candidate. Include `build/srmodels/srmodels.bin` in the `model` partition of system updates. It contains both models and the vocabulary. The component depends on the ESP-Mosaico BSP and ESP-IDF partition, memory and task APIs.

## Local and Studio modes

The standard build needs no cloud keys. With no Studio configuration, the device handles both wake phrases and fixed commands locally. After pairing, `STUDIO_AGENT=1` in `studio.h` enables Studio conversations. The device uses only the paired `/partial`, `/agent` and `/speak` endpoints for recognition, decisions and speech synthesis. If Studio is unavailable, the device never switches to a direct cloud connection. See the [Studio configuration guide](../../tools/studio/PROVIDERS.md) for local recognition and model selection. Legacy `setup.h` remains available for existing devices. New devices need no such configuration.

## Startup and callbacks

Call `app_media_set_reference(app_speech_playback)` before starting the media service. Before each speaker write, the media task passes the mono 16 kHz PCM output and its sample count. Open the speaker before starting the microphone to avoid initializing the shared I²S interface concurrently.

For network recognition, configure callbacks in the same startup task before starting audio input. Omit the network hooks or pass null pointers for local recognition only. After startup the network hooks stay fixed until reboot.

```c
app_speech_set_mode(APP_SPEECH_MUTED);
app_speech_set_cloud(is_voice_online, recognize_command);
app_speech_set_partial(copy_command_preview); // Optional
esp_err_t err = app_speech_start(enqueue_command, copy_recording_block);
if (err == ESP_OK) {
    unsigned route = app_speech_set_mode(APP_SPEECH_PASSIVE);
    // Retain route to reject stale UI events.
}
```

Once `app_speech_start` succeeds, the microphone, models, tasks and callbacks remain active until reboot. Missing required callbacks return `ESP_ERR_INVALID_ARG`. A second start returns `ESP_ERR_INVALID_STATE`. Insufficient resources return `ESP_ERR_NO_MEM`. An unavailable microphone returns `ESP_ERR_NOT_FOUND` or a codec error. Models load asynchronously. If loading fails, recording and touch-activated network recognition remain available.

| Mode | Input handling |
| --- | --- |
| 0 PASSIVE | No commands or messages. Used for home screen listening and reply playback. |
| 1 COMMAND | Capture and recognize the current command. |
| 2 MUTED | Ignore commands during prompts and saves. |
| 3 RECORDING | Record a message. Pass 320 signed 16-bit samples to the recording callback every 20 ms. |

Call `app_speech_set_mode` from a regular task or callback. It immediately returns a new route number and cancels the previous operation even when the mode is unchanged. The microphone task reports results with `on_event(command, route, clip)`. Check the current route for every event, including WAKE.

| Command | Use of `clip` |
| --- | --- |
| 2, 3, 4 | Play video, music or recorded audio respectively. Library IDs run from 1 to `0x5fffffff`. |
| 4 | Also accepts synthesized replies (`0x60000000` through `0x7ffffffe`) and local recordings (`0x80000000` plus a sequence number from 1 to 1024, oldest first). |
| 22, 24, 25, 26 | Open the video, music, voice or picture menu respectively. Set `clip` to 0. |
| 23 | Show a picture by library ID. |
| 27 | Set volume from 1 to 85. |

Callbacks on the microphone task must return quickly. A recording pointer is valid only during its callback. Check that the recording session is still active, copy the data and save it asynchronously.

## Interruption and echo control

Wake permission is independent of microphone routing and enabled by default. On every screen change, the UI first calls `app_speech_allow_wake(on_home)` to allow wake detection only on the home screen. Disabling it stops wake detection, reference audio buffering and echo filtering. Voice commands, recording, speaker level monitoring and the current reply download continue.

Returning home discards incomplete input frames and skips about 90 ms of microphone input to exclude residual audio from the capture queue. Duplicate wakes are ignored for about 500 ms after each detection. If permission changes during a read or detection, the old event is discarded.

The device keeps 192 ms of speaker reference audio locally to estimate delay and gain between speaker and microphone. It subtracts strongly correlated speaker output only from the wake detector's private input, preserving the child's voice. Reference audio never leaves the device. This method addresses linear echo. Speaker distortion and room reverberation may still cause false wakes. Avoid saying the full wake phrase in prompts.

## Command recognition

Children can say 看小火车 (watch the little train), 听歌 (play music), 听录音 (play recordings), 我要留言 (leave a message), 暂停 (pause), 继续 (resume), 下一首 (next), 上一首 (previous), 回家 (home) or 再来一遍 (repeat).

### Capture and silence detection

The offline recognition window is about 8 seconds. The device captures a command for the configured network service only in COMMAND mode while `connected()` is true. Network callbacks never receive wake listening, prompts or recorded messages.

By default the first 200 ms are ignored to clear residual transmit and receive DMA data. If the last four consecutive 25 ms speaker reference blocks are silent and the newest arrived within 100 ms, the first three blocks count toward that interval, leaving a 125 ms guard.

Normally 100 ms of accumulated speech qualifies for submission. After a quiet baseline, 200 ms of soft speech also qualifies. Isolated sounds stop accumulating after a gap of 200 ms. Once speech totals about a third of a second, 500 ms of trailing silence ends capture. Shorter clips get 640 ms. Capture lasts at most 5 seconds. Silent turns make no network request.

### Live captions

The optional `app_speech_set_partial` callback lets the UI show text during capture. For an online command the first preview follows 650 ms of detected speech. Later previews are at least 750 ms apart, rounded to microphone frames. Each callback borrows the cumulative mono 16 kHz PCM from the beginning of that turn, up to 80,000 samples. Previews use the same padding and privacy protections as full recognition.

The callback runs on the microphone task. Copy immediately to an available buffer or drop the preview. Never retain the pointer, wait for a lock or perform network I/O. On capture completion, disconnection, read error, a new wake or cancellation, the callback receives one `(NULL, 0, route, true)`. This includes silent and short turns with no previews. Cancel asynchronous recognition promptly and discard late text by route. Only full recognition can trigger a command. Previews are for display.

### Worker and fallback behavior

`connected` must be fast and thread-safe because both capture and recognition tasks call it. A single worker with a 16 KiB stack calls `recognize(samples, count, &clip)`. Read the 16 kHz mono PCM only during the callback and never keep its pointer. Network processing adapts to progress and stops after at most 30 seconds. The worker sends a usable result as soon as it is ready.

| Result | Meaning |
| --- | --- |
| 20 | No match. |
| 21 | Ask the user to choose among multiple matches. Use only when a choice is required. |
| 28 | No text recognized, or a microphone read failed after speech was detected. |
| 29 | Network, model or speech synthesis failure. |

Local recognition may supply a fallback if the worker fails to initialize, the connection drops, the callback returns 0 or a command is invalid. If the turn began online, a fallback cannot start a recording. Explicitly offline turns can still start a voice message by command. After speech is detected, a timeout, callback result 12 or lack of a usable fallback reports 29. An entirely quiet turn ends as no input without a network request.

The capture task and recognition worker each have a 160,000-byte PSRAM buffer. A new wake can start capture while the previous network request is still running. After capture, only one command for the current route stays queued. The tasks swap buffers when the worker becomes available. An undispatched command expires after 13.8 seconds. Once dispatched, the total wait including queue time is limited to 30.3 seconds. Cancellation, timeout or disconnection clears any unsent command. Requests already sent cannot be recalled. The worker clears the audio when it returns and discards stale results.

### Streaming replies and UI state

Studio returns up to 20 seconds of mono 16 kHz S16LE speech. After buffering 150 ms of PCM, the synthesis thread calls `app_speech_reply_ready(clip)` to notify the capture task early. Each turn can send at most one playback event. Short replies start playing on a valid end marker.

Check `app_speech_turn_active()` periodically during transfer. Stop receiving the previous reply when a new command begins. Requests already sent cannot be recalled. While waiting for headers or response data, each idle read waits at most 220 ms before checking the route and deadline again. DNS, TLS, writes and other low-level network operations can still take longer. Playback reads only complete samples marked available and waits up to about 1.2 seconds when it runs out. Failed partial replies cannot be replayed. Interruption and cancellation never free buffers another task is reading.

The `toy_voice` log reports capture, trailing silence and queue time. The `xiaote_voice` log reports HTTP stages, time from the start of recognition to the first playable segment (`first_pcm_ms`) and buffered audio duration (`buffered_ms`), all in milliseconds. The speaker may start later than the first playable segment. Logs omit question text and audio.

The UI passes the route from its latest `app_speech_set_mode` call to `app_speech_route_thinking(route)`. It shows the thinking animation from the time a command enters the queue until the UI consumes the result or changes routes. The microphone task switches to passive listening before delivering the event. At that point `app_speech_thinking()` already returns false, but the saved route still gives the UI the correct state.

## Verification

After building the firmware, run `sh components/app_speech/tests/run.sh` and `sh tests/run.sh` from the project directory. The macOS host tests check ESP-SR headers, the Mandarin pinyin vocabulary, both wake phrases and the packaged models. They simulate microphone input, task changes, inference and network responses.

Coverage includes wake detection during prompts, playback and saves, interruption across routes, recording isolation, synthesized echo, simultaneous speech, three kinds of remote media, network timeouts and fallback errors. The tests also check waking again during a pending request, audio isolation and the timing of the thinking animation. Children's pronunciation, speaker echo, ambient noise and live network services still need hardware testing.

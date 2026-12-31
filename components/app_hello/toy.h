#pragma once
#include <stdbool.h>

typedef enum { HOUSE, MOVIE, SONG, MESSAGES, REC, ASK, NOTICE, GALLERY, LESSON, LABORATORY } screen_t;
typedef enum { PASSIVE, COMMAND, MUTE, RECORDING } mic_t;
typedef enum { IDLE, SAY, PLAY, HOLD, CONTINUE, STOP, CAPTURE, COMMIT } effect_t;
typedef enum {
    IGNORE, WAKE, VIDEO, MUSIC, LISTEN, RECORD, PAUSE, RESUME, NEXT, PREV, HOME, REPEAT,
    TIMEOUT, FINISHED, SAVED, EMPTY, FAILED, AUTO_STOP, FINISH,
    NOT_FOUND=20, CLARIFY, BROWSE, PHOTO=23, BROWSE_MUSIC, BROWSE_MESSAGES, BROWSE_PHOTOS,
    SET_VOLUME=27, SPEECH_UNCLEAR, SERVICE_ERROR, RETURN_ASK, START_RECORD, READING, PICK, OPEN_LAB, OPEN_FAMILY, OPEN_STORY
} action_t;
typedef struct {
    screen_t screen;
    effect_t fx;
    mic_t mic;
    unsigned token, clip, photo_clip;
    unsigned start_ms; // Music only, initial offset for a new playback selection.
    unsigned reply_turns; // Nonzero only for a new assistant reply or its follow-up.
    int track;
    const char *prompt;
    bool paused, ended, saving, was_paused, wake_after_save, photo, background;
    bool retrying; // Only one automatic retry before a fresh wake or a completed answer.
} toy_t;

// High-bit IDs are private to the device. The recording number is stable
// across appends, while the playback API addresses the newest recording as 0.
#define RECORDING_BASE 0x80000000u
enum { RECORDING_LIMIT=1024 };
static inline int toy_recording_index(unsigned clip,unsigned count)
{
    unsigned number=clip-RECORDING_BASE;
    return number && number<=count && number<=RECORDING_LIMIT ? (int)(count-number) : -1;
}

toy_t toy_start(void);
bool toy_audio(toy_t toy);
screen_t toy_page(toy_t toy);
action_t toy_media_kind(toy_t toy);
bool toy_on_panel(int x,int y);
action_t toy_hit(toy_t toy, int x, int y);
toy_t toy_select(toy_t toy, action_t action, unsigned token, int tracks, unsigned clip);
toy_t toy_next(toy_t toy, action_t action, unsigned token, int tracks);

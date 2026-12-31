#include "toy.h"
#include <stddef.h>

enum { REPLY_MIN=0x60000000, REPLY_MAX=0x7ffffffe, MAX_REPLY_TURNS=6 };

static toy_t stop(toy_t s)
{
    return (toy_t){.screen=HOUSE, .fx=STOP, .token=s.token+1};
}

static bool player(screen_t screen)
{
    return screen==MOVIE || screen==SONG || screen==MESSAGES;
}

static toy_t say(toy_t s, screen_t page, const char *prompt)
{
    return (toy_t){.screen=page, .prompt=prompt, .mic=MUTE, .fx=SAY, .token=s.token+1};
}

static toy_t retry_once(toy_t s, const char *prompt)
{
    // A second failure still reports the problem, then NOTICE returns home.
    toy_t cue=say(s,s.retrying ? NOTICE : ASK,prompt);
    cue.retrying=true;
    return cue;
}

toy_t toy_start(void)
{
    return say((toy_t){0}, HOUSE, "start");
}

static bool is_answer(toy_t s)
{
    return s.screen==MESSAGES && s.clip>=REPLY_MIN && s.clip<=REPLY_MAX;
}

action_t toy_media_kind(toy_t s)
{
    if (s.photo_clip || s.screen==MOVIE) return s.photo ? PHOTO : VIDEO;
    if (!s.clip || is_answer(s)) return IGNORE;
    if (s.screen==SONG) return MUSIC;
    return s.screen==MESSAGES ? LISTEN : IGNORE;
}

bool toy_audio(toy_t s)
{
    return s.clip && !s.prompt && (s.screen==SONG || (s.screen==MESSAGES && !is_answer(s)));
}

screen_t toy_page(toy_t s)
{
    // Keep the media token, clip and pause state while the bear has the screen.
    if (s.mic==COMMAND || s.screen==NOTICE) return ASK;
    if (is_answer(s) && !s.paused && !s.ended) return ASK;
    if (s.photo_clip) return MOVIE;
    if (toy_audio(s)) return s.background ? HOUSE : GALLERY;
    return s.screen;
}

bool toy_on_panel(int x,int y)
{
    if (x<0 || y<0 || x>=480 || y>=480) return false;
    int dx=x<240?x:479-x, dy=y<240?y:479-y;
    return dx>=60 || dy>=60 || (60-dx)*(60-dx)+(60-dy)*(60-dy)<=3600;
}

action_t toy_hit(toy_t s, int x, int y)
{
    if (!toy_on_panel(x,y)) return IGNORE;
    if (toy_page(s)==HOUSE) {
        int dx=x<240?x:479-x, dy=y<240?y:479-y;
        if ((x-240)*(x-240)+(y-240)*(y-240)<=76*76) return WAKE;
        if ((x-240)*(x-240)+(y-80)*(y-80)<=61*61) return OPEN_FAMILY;
        if ((x-240)*(x-240)+(y-400)*(y-400)<=61*61) return OPEN_STORY;
        if (x<70 && y>=206 && y<274) return OPEN_LAB;
        if (x>=410 && y>=206 && y<274) return BROWSE_MESSAGES;
        if (dx<9 || dy<9 || dx>236 || dy>236) return IGNORE;
        if (y<240) return x<240 ? BROWSE : MUSIC;
        return x<240 ? READING : RECORD;
    }
    if (toy_page(s)==LESSON || toy_page(s)==LABORATORY) return x<=103 && y<=103 ? HOME : PICK;
    if (s.saving) return IGNORE;
    if (toy_page(s)==ASK) return x<=98 && y<=98 ? HOME : WAKE;
    if (toy_page(s)==GALLERY) return VIDEO;
    if (x<=117 && y<=117) return HOME;
    if (s.photo) return IGNORE;
    if (s.screen==REC) {
        bool mic=(x-240)*(x-240)+(y-221)*(y-221)<=135*135;
        if (s.mic!=RECORDING) return mic ? START_RECORD : IGNORE;
        // The red stop button is a 214 x 98 capsule below the microphone.
        int dx=x<182 ? x-182 : x>298 ? x-298 : 0;
        return mic || dx*dx+(y-413)*(y-413)<=49*49 ? FINISH : IGNORE;
    }
    if (s.prompt || (x-240)*(x-240)+(y-240)*(y-240)>79*79) return IGNORE;
    return s.ended || s.paused ? RESUME : PAUSE;
}

static toy_t play(toy_t s, int index)
{
    return (toy_t){.screen=s.screen, .fx=PLAY, .token=s.token+1, .track=index,
                   .clip=s.clip, .photo=s.photo, .background=s.background, .photo_clip=s.photo_clip};
}

static toy_t completed(toy_t s)
{
    if (s.photo && !s.photo_clip) return s; // EOF only means the still frame was delivered.
    if (s.screen==NOTICE && s.wake_after_save) return say(s,ASK,"bear");
    if (s.screen==NOTICE) return stop(s);
    if (is_answer(s) && !s.prompt && s.mic==PASSIVE) {
        if (!s.reply_turns || s.paused || s.reply_turns>=MAX_REPLY_TURNS) return stop(s);
        // The media worker has drained the speaker. Switch the mic route once,
        // with no extra prompt. Keep the clip solely for a spoken replay request.
        return (toy_t){.screen=ASK, .mic=COMMAND, .token=s.token+1,
                       .clip=s.clip, .reply_turns=s.reply_turns};
    }
    if (s.screen==ASK || s.screen==HOUSE) {
        s.mic=s.screen==ASK ? COMMAND : PASSIVE;
    } else if (s.screen==REC) {
        return s; // Speaker completion never opens the recording microphone.
    } else if (s.prompt) {
        return play(s,s.track);
    } else {
        s.ended=true;
        s.paused=true;
        // A final audio block can complete just after the child wakes the toy.
        if (s.mic!=COMMAND) s.mic=PASSIVE;
    }
    s.prompt=NULL;
    return s;
}

static toy_t transport(toy_t s, action_t action, int tracks)
{
    if (tracks<=0 && (!s.clip || action==NEXT || action==PREV)) {
        return action==WAKE ? say(s,ASK,"bear") : say(s,NOTICE,"missing");
    }
    if (action==NEXT || action==PREV) {
        s.clip=0;
        int delta=action==NEXT ? 1 : tracks-1;
        return play(s,(s.track+delta)%tracks);
    }
    if (action==REPEAT || (action==RESUME && s.ended)) return play(s,s.track);
    // A wake can beat the final audio completion. Honor a new command, but
    // never leave a finished reply on a paused player after silence or pause.
    if (is_answer(s) && s.ended && (action==TIMEOUT || action==PAUSE)) return stop(s);
    if (s.prompt) return s;
    if (action==WAKE) {
        if (s.mic!=COMMAND) s.was_paused=s.paused;
        s.retrying=false;
        s.mic=COMMAND;
        s.paused=true;
        s.fx=HOLD;
    } else if (action==PAUSE || action==RESUME || (action==TIMEOUT && s.mic==COMMAND)) {
        s.mic=PASSIVE;
        s.paused=s.ended || action==PAUSE || (action==TIMEOUT && s.was_paused);
        s.fx=s.paused ? HOLD : CONTINUE;
    }
    return s;
}

static toy_t recording(toy_t s, action_t action)
{
    if (!s.saving && s.mic!=RECORDING) {
        if (action!=START_RECORD) return s;
        return (toy_t){.screen=REC, .mic=RECORDING, .fx=CAPTURE, .token=s.token+1};
    }
    if (s.saving && s.wake_after_save && (action==SAVED || action==EMPTY))
        return say(s,ASK,"bear");
    if (action==WAKE) {
        s.wake_after_save=true;
        if (s.saving) {
            s.mic=PASSIVE;
            return s;
        }
        action=FINISH; // Same token until the recorder acknowledges the commit.
    }
    if (action==EMPTY) return say(s,NOTICE,"empty");
    if (s.saving && action==SAVED) return say(s,MESSAGES,"replay");
    if (!s.saving && s.mic==RECORDING && (action==AUTO_STOP || action==FINISH)) {
        s.mic=MUTE;
        s.saving=true;
        s.fx=COMMIT;
    }
    return s;
}

toy_t toy_next(toy_t s, action_t action, unsigned token, int tracks)
{
    s.fx=IDLE;
    if (action>=FINISHED && action<=AUTO_STOP && token!=s.token) return s;
    if (s.screen==LESSON || s.screen==LABORATORY) return action==HOME ? stop(s) : s;
    if (((action==OPEN_LAB || action==OPEN_STORY) && toy_page(s)==HOUSE) ||
        (action==OPEN_FAMILY && (toy_page(s)==HOUSE || toy_page(s)==GALLERY)))
        return (toy_t){.screen=LABORATORY,.mic=MUTE,.fx=STOP,.token=s.token+1};
    if (action==READING && toy_page(s)==HOUSE)
        return (toy_t){.screen=LESSON,.mic=MUTE,.fx=STOP,.token=s.token+1};
    if (action==RETURN_ASK && !s.saving) return say(s,ASK,"bear");
    if (action==WAKE && (s.prompt || s.screen==NOTICE)) return say(s,ASK,"bear");
    if (action==FAILED) {
        // A missing or stalled local cue must not end the retry turn.
        if (s.screen==ASK && s.prompt)
            return (toy_t){.screen=ASK,.mic=COMMAND,.token=s.token+1,.retrying=s.retrying};
        if (is_answer(s)) {
            if (s.mic!=COMMAND) return retry_once(s,"missing");
            // The child interrupted this stream. Keep the new microphone route.
            s.ended=true;
            s.paused=true;
            return s;
        }
        if (player(s.screen) && s.mic==COMMAND) return say(s,ASK,"bear");
        if (s.wake_after_save) {
            if (s.screen==NOTICE) return say(s,ASK,"bear");
            toy_t warning=say(s,NOTICE,"storage");
            warning.wake_after_save=true;
            return warning;
        }
        if (s.screen==NOTICE) return stop(s);
        return say(s,NOTICE,s.screen==REC ? "storage" : "missing");
    }
    bool browse=action==BROWSE || action==BROWSE_MUSIC || action==BROWSE_MESSAGES || action==BROWSE_PHOTOS;
    if (toy_audio(s) && s.mic!=COMMAND) {
        if (action==WAKE && s.background) return say(s,ASK,"bear");
        if (action==HOME || browse) {
            s.background=action==HOME;
            s.photo_clip=0;
            s.photo=false;
            return s;
        }
    }
    if (action==HOME && !s.saving) return stop(s);
    if (action==FINISHED) return completed(s);
    if (s.screen==REC) return recording(s,action);
    if (browse)
        return (toy_t){.screen=GALLERY,.fx=STOP,.token=s.token+1};
    if (action==SPEECH_UNCLEAR) return s.mic==COMMAND ? stop(s) : s;
    if (action==SERVICE_ERROR) return retry_once(s,"missing");
    if (action==SET_VOLUME) {
        // A volume adjustment during media playback restores the pre-wake
        // pause state. An interrupted assistant response must stay cancelled.
        if (player(s.screen) && !is_answer(s) && s.mic==COMMAND) return transport(s,TIMEOUT,tracks);
        return say(s,ASK,"bear");
    }
    if (action==NOT_FOUND) return say(s,NOTICE,"nomatch");
    if (action==CLARIFY) return retry_once(s,"clarify");
    if (action==RECORD) return (toy_t){.screen=REC, .mic=MUTE, .fx=STOP, .token=s.token+1};
    if (action>=VIDEO && action<=LISTEN) {
        if (tracks<=0) return say(s,NOTICE,"missing");
        if (action==VIDEO) return say(s,MOVIE,"video");
        if (action==MUSIC) return say(s,SONG,"music");
        return say(s,MESSAGES,"listen");
    }
    if ((s.reply_turns || is_answer(s)) && s.mic==COMMAND) {
        if (action==TIMEOUT) return stop(s);
        if (s.screen==ASK && action==REPEAT) {
            s.screen=MESSAGES;
            return play(s,0); // Explicit replay does not open another turn.
        }
    }
    if (player(s.screen)) return transport(s,action,tracks);
    if (action==WAKE || (s.screen==ASK && s.mic==COMMAND && action>=PAUSE && action<=REPEAT))
        return say(s,ASK,"bear");
    if (action==TIMEOUT && s.mic==COMMAND) return stop(s);
    return s;
}

toy_t toy_select(toy_t s, action_t action, unsigned token, int tracks, unsigned clip)
{
    if (action==FINISHED && s.token==token && s.screen==SONG && toy_audio(s) && clip &&
        !s.paused && s.mic==PASSIVE) {
        s.clip=clip;
        return play(s,0);
    }
    if (toy_audio(s) && toy_page(s)==GALLERY && action==toy_media_kind(s) && clip==s.clip)
        return toy_next(s,s.paused ? RESUME : PAUSE,0,tracks);
    if (action==PHOTO && s.screen!=REC) {
        if (!clip || clip>=REPLY_MIN) return say(s,NOTICE,"nomatch");
        if (toy_audio(s)) {
            s.fx=IDLE;
            s.photo=true;
            s.photo_clip=clip;
            s.background=false;
            return s;
        }
        return (toy_t){.screen=MOVIE,.photo=true,.fx=PLAY,.token=s.token+1,.clip=clip};
    }
    if (toy_media_kind(s) && (action==NEXT || action==PREV)) {
        if (s.photo_clip) {
            if (clip && clip<REPLY_MIN) s.photo_clip=clip;
            s.fx=IDLE;
            return s;
        }
        if (clip && clip!=s.clip) {
            s.clip=clip;
            return play(s,0);
        }
        // No other item. Keep playing, or finish the spoken command normally.
        return toy_next(s,s.mic==COMMAND ? TIMEOUT : IGNORE,0,1);
    }
    bool remote=clip && action>=VIDEO && action<=LISTEN;
    if (remote && tracks<=0) tracks=1;
    toy_t next=toy_next(s,action,token,tracks);
    if (remote && player(next.screen) && next.fx==SAY) {
        next.clip=clip;
        // Touch selections have an exact target. Start without an introduction.
        if (action==VIDEO || toy_page(s)==GALLERY || (action==LISTEN && clip>=RECORDING_BASE))
            return play(next,0);
        // The studio reserves these IDs for speech. Skip the recorded message introduction.
        if (action==LISTEN && clip>=REPLY_MIN && clip<=REPLY_MAX) {
            toy_t answer=play(next,0);
            answer.retrying=s.retrying; // Playback may fail before any answer reaches the child.
            bool replay=clip==s.clip && (s.screen==MESSAGES || s.screen==ASK);
            if (!replay) answer.reply_turns=s.reply_turns+1;
            return answer;
        }
    }
    return next;
}

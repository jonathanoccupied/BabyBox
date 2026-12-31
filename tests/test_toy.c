#include "toy.h"
#include "library.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>

static void course_storage(void)
{
    library_t lib={0};
    uint32_t packet[90]={0x31424444,1,6,40,0,0};
    memcpy(packet+6,"reading",8);
    uint8_t raw[128]="RE01....HZ01";
    uint8_t out[128],*p=(uint8_t *)(packet+10);
    memcpy(p,raw,sizeof raw);
    packet[4]=sizeof raw;
    assert(library_open(&lib,packet,sizeof(packet)));
    clip_t legacy=library_get(&lib,6,0,"reading");
    assert(library_course_size(legacy)==sizeof raw);
    assert(library_read_course(legacy,out,sizeof out) && !memcmp(out,raw,sizeof out));
    memcpy(p,"REZ1",4);
    packet[11]=sizeof raw;
    uLongf n=sizeof(packet)-48;
    assert(compress(p+8,&n,raw,sizeof raw)==Z_OK);
    packet[4]=n+8;
    assert(library_open(&lib,packet,sizeof(packet)));
    clip_t zipped=library_get(&lib,6,0,"reading");
    memset(out,0,sizeof out);
    assert(library_course_size(zipped)==sizeof raw);
    assert(!library_read_course(zipped,out,12));
    assert(library_read_course(zipped,out,sizeof out) && !memcmp(out,raw,sizeof out));
    p[8]^=1;
    assert(!library_read_course(zipped,out,sizeof out));
    packet[11]=UINT32_MAX;
    assert(!library_open(&lib,packet,sizeof(packet)));
    assert(!library_course_size((clip_t){0}));
    packet[2]=9;
    memcpy(packet+6,"pictures",9);
    n=sizeof(packet)-40;
    assert(compress(p,&n,raw,sizeof raw)==Z_OK);
    packet[4]=n;
    assert(library_open(&lib,packet,sizeof packet));
    assert(library_read_atlas(&lib,out,sizeof out) && !memcmp(raw,out,sizeof out));
    assert(!library_read_atlas(&lib,out,sizeof out-1));
    p[0]^=1;
    assert(!library_read_atlas(&lib,out,sizeof out));
    packet[2]=10;
    assert(!library_open(&lib,packet,sizeof packet));
    memcpy(packet+6,"explore",8);
    assert(library_open(&lib,packet,sizeof packet));
    packet[2]=11;
    assert(!library_open(&lib,packet,sizeof packet));
    memcpy(packet+6,"story",6);
    memcpy(p,"ST01",4);
    assert(library_open(&lib,packet,sizeof packet));
    assert(library_count(&lib,11)==1 && library_get(&lib,11,0,"story").data==p);
    packet[2]=12;
    assert(!library_open(&lib,packet,sizeof packet));
}
static toy_t act(toy_t old, int action) {
    return toy_next(old, action, 0, 2);
}
static toy_t end(toy_t old) {
    return toy_next(old, FINISHED, old.token, 2);
}

static void assert_asking(toy_t state)
{
    assert(state.screen==ASK && state.fx==SAY && state.mic==MUTE);
    assert(!state.saving && !state.clip && !strcmp(state.prompt,"bear"));
    assert(end(state).mic==COMMAND);
}

static void test_global_wake(void)
{
    toy_t house=toy_start();
    toy_t ask=act(house,WAKE);
    toy_t prompts[]={house,ask,act(house,VIDEO),act(house,MUSIC),act(house,LISTEN),
                     act(house,NOT_FOUND),act(house,CLARIFY)};
    for (size_t i=0;i<sizeof(prompts)/sizeof(prompts[0]);i++) {
        toy_t before=prompts[i];
        toy_t after=act(before,WAKE);
        assert_asking(after);
        assert(after.token!=before.token);
        assert(toy_next(after,FINISHED,before.token,1).mic==MUTE);
    }
    assert_asking(act(end(ask),WAKE));
    toy_t video=end(act(house,VIDEO));
    toy_t awake=act(video,WAKE);
    toy_t at_end=end(awake);
    assert(at_end.ended && at_end.paused && at_end.mic==COMMAND);
    assert(act(at_end,REPEAT).fx==PLAY);
    assert_asking(toy_next(awake,FAILED,awake.token,1));
    assert_asking(toy_next(video,WAKE,0,0));
    toy_t ready=act(house,RECORD);
    assert(ready.screen==REC && ready.mic==MUTE && ready.fx==STOP && !ready.prompt);
    toy_t rec=act(ready,toy_hit(ready,240,221));
    toy_t interrupted=act(rec,WAKE);
    assert(interrupted.screen==REC && interrupted.fx==COMMIT && interrupted.saving);
    assert(interrupted.mic!=RECORDING && interrupted.token==rec.token);
    assert(interrupted.wake_after_save);
    assert(act(interrupted,WAKE).fx==IDLE);
    assert(toy_next(interrupted,SAVED,rec.token-1,1).screen==REC);
    toy_t after_save=toy_next(interrupted,SAVED,rec.token,1);
    assert_asking(after_save);
    assert(!after_save.wake_after_save && after_save.token!=rec.token);
    assert(toy_next(after_save,FAILED,rec.token,1).screen==ASK);
    assert_asking(toy_next(interrupted,EMPTY,rec.token,1));
    toy_t failed=toy_next(interrupted,FAILED,rec.token,1);
    assert(failed.screen==NOTICE && !strcmp(failed.prompt,"storage"));
    assert_asking(end(failed));
    assert_asking(toy_next(failed,FAILED,failed.token,1));
    toy_t saving=act(rec,FINISH);
    toy_t pending=act(saving,WAKE);
    assert(pending.fx==IDLE && pending.mic!=saving.mic && pending.saving);
    assert_asking(toy_next(pending,SAVED,pending.token,1));
    assert_asking(act(toy_next(saving,SAVED,saving.token,1),WAKE));
}

static void test_remote_players(void)
{
    for (action_t action=VIDEO;action<=LISTEN;action++) {
        toy_t prompt=toy_select(toy_start(),action,0,0,61);
        assert(prompt.fx==(action==VIDEO ? PLAY : SAY) && prompt.clip==61);
        toy_t active=action==VIDEO ? prompt : toy_next(prompt,FINISHED,prompt.token,0);
        assert(active.fx==PLAY && active.clip==61);
        toy_t awake=toy_next(active,WAKE,0,0);
        assert(awake.mic==COMMAND && awake.fx==HOLD && awake.clip==61);
        assert(toy_next(awake,TIMEOUT,0,0).fx==CONTINUE);
        assert(toy_next(awake,REPEAT,0,0).fx==PLAY && toy_next(awake,REPEAT,0,0).clip==61);
        assert(toy_next(awake,NEXT,0,0).screen==NOTICE);
        assert(toy_next(end(active),RESUME,0,0).clip==61);
        assert(!act(active,NEXT).clip && toy_page(act(active,HOME))==HOUSE);
        if (action!=VIDEO) assert(act(active,HOME).clip==61);
    }
    assert(!toy_select(toy_start(),RECORD,0,1,77).clip);
}

static toy_t answer(toy_t state, unsigned clip)
{
    return toy_select(state,LISTEN,0,0,clip);
}

static void assert_followup(toy_t state)
{
    assert(state.screen==ASK && state.mic==COMMAND && state.fx==IDLE);
    assert(!state.prompt && !state.paused && !state.ended && !state.saving);
}

static void assert_stopped(toy_t state)
{
    assert(state.screen==HOUSE && state.fx==STOP && state.mic==PASSIVE);
    assert(!state.prompt && !state.clip);
}

static void test_quiet_and_retry(void)
{
    toy_t listening=end(act(toy_start(),WAKE));
    toy_t reply=answer(listening,0x6000000a);
    toy_t followup=end(reply);
    assert_stopped(act(listening,SPEECH_UNCLEAR));
    assert_stopped(act(followup,SPEECH_UNCLEAR));
    assert_stopped(act(act(reply,WAKE),SPEECH_UNCLEAR));
    assert(act(reply,SPEECH_UNCLEAR).fx==IDLE); // No live microphone route.
    assert_stopped(act(listening,TIMEOUT));
    toy_t cue=act(listening,SERVICE_ERROR);
    assert(cue.fx==SAY && !strcmp(cue.prompt,"missing"));
    toy_t retry=end(cue);
    assert_followup(retry);
    assert_stopped(act(retry,SPEECH_UNCLEAR));
    assert_stopped(act(retry,TIMEOUT));
    assert(act(retry,RECORD).screen==REC); // A local command still succeeds.
    toy_t last=act(retry,SERVICE_ERROR);
    assert(last.fx==SAY && !strcmp(last.prompt,"missing"));
    assert_stopped(end(last));
    assert_stopped(toy_next(last,FAILED,last.token,0));
    toy_t ambiguous=act(listening,CLARIFY);
    assert_followup(end(ambiguous));
    assert_stopped(end(act(end(ambiguous),CLARIFY)));
    assert_stopped(end(act(end(ambiguous),SERVICE_ERROR)));
    // A missing cue and a broken answer must not each start another retry loop.
    toy_t failed=toy_next(cue,FAILED,cue.token,0);
    assert_followup(failed);
    assert_stopped(end(act(failed,SERVICE_ERROR)));
    toy_t answer_retry=toy_next(reply,FAILED,reply.token,0);
    assert_stopped(end(act(end(answer_retry),SERVICE_ERROR)));
    toy_t broken=answer(end(answer_retry),0x6000000c);
    assert_stopped(end(toy_next(broken,FAILED,broken.token,0)));
    assert_followup(end(act(act(broken,WAKE),SERVICE_ERROR)));
    toy_t recovered=end(answer(retry,0x6000000b));
    assert_followup(recovered);
    assert_followup(end(act(recovered,SERVICE_ERROR)));
    assert_followup(end(act(end(act(retry,WAKE)),SERVICE_ERROR)));
}

static void test_followup(void)
{
    toy_t prompt=end(act(toy_start(),WAKE));
    toy_t first=answer(prompt,0x60000000);
    assert(toy_hit(first,240,240)==WAKE && toy_hit(first,56,60)==HOME);
    assert(toy_hit(first,109,105)==WAKE); // Top of the left ear.
    assert(toy_hit(end(act(toy_start(),MUSIC)),109,105)==HOME);
    assert(toy_hit(act(first,WAKE),80,370)==WAKE);
    assert(first.screen==MESSAGES && first.fx==PLAY && first.mic==PASSIVE);
    toy_t next=end(first);
    assert_followup(next);
    assert(next.token!=first.token);
    assert_followup(toy_next(next,FINISHED,first.token,1));
    assert_followup(toy_next(next,FAILED,first.token,1));
    assert_stopped(act(next,TIMEOUT));
    assert_stopped(act(next,HOME));
    assert_stopped(act(next,toy_hit(next,54,56)));
    assert_asking(act(next,toy_hit(next,236,210)));
    assert_asking(act(next,toy_hit(next,116,355)));
    assert_asking(act(next,toy_hit(next,359,350)));
    assert(act(next,RECORD).screen==REC);
    toy_t second=answer(next,0x7ffffffe);
    assert(second.fx==PLAY && second.clip==0x7ffffffe && second.mic==PASSIVE);
    assert(toy_next(second,FINISHED,first.token,0).screen==MESSAGES);
    assert_followup(end(second));
    assert_stopped(act(second,HOME));
    toy_t cancelled=act(second,HOME);
    assert(toy_next(cancelled,FINISHED,second.token,0).screen==HOUSE);
    toy_t retry=toy_next(second,FAILED,second.token,0);
    assert(retry.screen==ASK && retry.fx==SAY && !strcmp(retry.prompt,"missing"));
    assert(end(retry).mic==COMMAND);
    assert(toy_next(retry,FAILED,second.token,0).prompt==retry.prompt);
    // The bundled retry cue itself can fail. Keep accepting commands and
    // ignore a late speaker completion from that cue.
    toy_t listening=toy_next(retry,FAILED,retry.token,0);
    assert_followup(listening);
    assert(listening.token!=retry.token);
    assert_followup(toy_next(listening,FINISHED,retry.token,0));
}

static void test_reply_interruptions(void)
{
    toy_t playing=answer(toy_start(),0x60000017);
    toy_t interrupted=act(playing,WAKE);
    assert(interrupted.fx==HOLD && interrupted.mic==COMMAND);
    assert_stopped(act(interrupted,TIMEOUT));
    // A speaker error while the child is already talking belongs to the old turn.
    toy_t old_error=toy_next(interrupted,FAILED,interrupted.token,1);
    assert(old_error.mic==COMMAND && old_error.fx==IDLE && old_error.token==interrupted.token);
    assert_stopped(act(old_error,TIMEOUT));
    assert_stopped(act(end(interrupted),TIMEOUT));
    assert_followup(end(answer(interrupted,0x60000018)));
    toy_t paused=act(playing,PAUSE);
    assert(toy_page(paused)==MESSAGES && toy_hit(paused,240,240)==RESUME);
    assert_stopped(end(paused)); // Completion raced the pause.
    toy_t resumed=act(paused,RESUME);
    assert(toy_page(resumed)==ASK && resumed.fx==CONTINUE);
    assert_followup(end(resumed));
    assert(toy_page(interrupted)==ASK && toy_hit(interrupted,240,240)==WAKE);
    toy_t replays[]={act(playing,REPEAT),act(end(playing),REPEAT),act(interrupted,REPEAT),
                     act(end(interrupted),RESUME),answer(end(playing),playing.clip)};
    for (size_t i=0;i<sizeof(replays)/sizeof(replays[0]);i++) {
        toy_t replay=replays[i];
        assert(replay.fx==PLAY && replay.screen==MESSAGES && replay.clip==playing.clip);
        assert_stopped(end(replay));
        assert_stopped(act(act(replay,WAKE),TIMEOUT));
        assert_stopped(act(end(act(replay,WAKE)),TIMEOUT));
        assert_stopped(act(end(act(replay,WAKE)),PAUSE));
        assert_stopped(end(act(act(replay,PAUSE),RESUME)));
    }
    assert(end(act(playing,NEXT)).mic==PASSIVE);
    assert(end(act(playing,PREV)).mic==PASSIVE);
    assert(end(end(answer(toy_start(),0x5fffffff))).mic==PASSIVE);
    assert(end(end(answer(toy_start(),0x7fffffff))).mic==PASSIVE);
    assert(end(end(toy_select(toy_start(),MUSIC,0,1,0x60000000))).mic==PASSIVE);
    assert(end(end(toy_select(toy_start(),VIDEO,0,1,0x60000000))).mic==PASSIVE);
    toy_t ordinary=end(end(act(toy_start(),LISTEN)));
    assert(ordinary.ended && ordinary.paused && toy_page(ordinary)==MESSAGES);
    assert(toy_hit(ordinary,240,240)==RESUME && ordinary.mic==PASSIVE);
}

static void test_conversation_limit(void)
{
    toy_t state=end(act(toy_start(),WAKE));
    for (unsigned i=0;i<6;i++) {
        state=answer(state,0x60000000+i);
        assert(state.fx==PLAY);
        state=end(state);
        if (i<5) assert_followup(state);
    }
    assert_stopped(state);
    assert_followup(end(answer(end(act(state,WAKE)),0x60000020)));
}

int main(void) {
    course_storage();
    test_global_wake();
    test_remote_players();
    test_quiet_and_retry();
    test_followup();
    test_reply_interruptions();
    test_conversation_limit();
    // Short-lived speech must not introduce itself as a voice recording.
    toy_t reply=toy_select(toy_start(),LISTEN,0,0,0x60000000);
    assert(reply.screen==MESSAGES && reply.fx==PLAY && reply.clip==0x60000000 && !reply.prompt);
    assert(act(reply,WAKE).mic==COMMAND && act(reply,WAKE).fx==HOLD);
    assert(act(end(reply),REPEAT).clip==reply.clip);
    assert(toy_select(reply,LISTEN,0,1,0x7ffffffe).fx==PLAY);
    assert(toy_select(reply,LISTEN,0,1,0x5fffffff).fx==SAY);
    assert(toy_select(reply,MUSIC,0,1,0x60000000).fx==SAY);
    toy_t home = toy_start();
    assert(home.screen==HOUSE && home.fx==SAY);
    assert(toy_hit(home,240,240)==WAKE && toy_hit(home,399,400)==RECORD);
    toy_t gallery=act(home,BROWSE);
    assert(gallery.screen==GALLERY && gallery.fx==STOP && gallery.mic==PASSIVE);
    assert(toy_hit(gallery,56,56)==VIDEO && toy_hit(gallery,240,240)==VIDEO);
    assert_asking(act(gallery,WAKE));
    assert(act(gallery,HOME).screen==HOUSE);
    assert(toy_hit(home,91,79)==BROWSE && toy_hit(home,377,77)==MUSIC);
    assert(toy_hit(home,78,370)==READING && toy_hit(home,1,1)==IGNORE);
    assert(toy_hit(home,440,240)==BROWSE_MESSAGES);
    assert(act(home,BROWSE_MESSAGES).screen==GALLERY);
    assert(toy_hit(home,35,240)==OPEN_LAB);
    assert(toy_hit(home,72,240)==IGNORE && toy_hit(home,239,150)==IGNORE);
    assert(toy_hit(home,240,400)==OPEN_STORY && toy_hit(home,240,330)==IGNORE);
    assert(toy_hit(home,150,402)==READING && toy_hit(home,351,397)==RECORD);
    toy_t story=act(home,OPEN_STORY);
    assert(story.screen==LABORATORY && story.mic==MUTE && story.fx==STOP);
    assert(act(story,HOME).screen==HOUSE);
    assert(toy_hit(home,225,60)==OPEN_FAMILY && act(home,OPEN_FAMILY).screen==LABORATORY);
    toy_t lab=act(home,OPEN_LAB);
    assert(lab.screen==LABORATORY && lab.fx==STOP && lab.mic==MUTE);
    assert(toy_hit(lab,55,55)==HOME && toy_hit(lab,125,180)==PICK);
    assert(end(lab).screen==LABORATORY && act(lab,WAKE).mic==MUTE);
    assert(act(lab,HOME).screen==HOUSE);
    toy_t reading=act(home,READING);
    assert(reading.screen==LESSON && reading.fx==STOP && reading.mic==MUTE);
    assert(toy_hit(reading,55,55)==HOME && toy_hit(reading,350,381)==PICK);
    assert(toy_next(reading,FINISHED,reading.token,0).screen==LESSON);
    assert(act(reading,HOME).screen==HOUSE);
    assert(toy_recording_index(0x80000004u,4)==0 && toy_recording_index(0x80000001u,4)==3);
    assert(toy_recording_index(0x80000005u,4)==-1 && toy_recording_index(0x80000000u,4)==-1);
    assert(toy_recording_index(0x5fffffffu,4)==-1 && toy_recording_index(0x60000001u,4)==-1);
    assert(toy_recording_index(0x80000400u,1024)==0 && toy_recording_index(0x80000401u,1024)==-1);
    toy_t ask=act(home,WAKE);
    assert(ask.screen==ASK && toy_hit(ask,333,370)==WAKE && toy_hit(ask,120,372)==WAKE);
    assert(end(ask).mic==COMMAND && act(end(ask),TIMEOUT).screen==HOUSE);
    for (int command=PAUSE;command<=REPEAT;command++) {
        if (command==HOME) continue;
        toy_t again=act(end(ask),command);
        assert(again.fx==SAY && again.screen==ASK && end(again).mic==COMMAND);
        assert(end(act(end(again),MUSIC)).screen==SONG);
    }
    assert(toy_hit(ask,241,458)==WAKE && toy_hit(home,239,102)==OPEN_FAMILY);
    assert(toy_hit(act(home,VIDEO),94,80)==HOME);
    assert(toy_hit(act(home,VIDEO),46,47)==HOME);
    assert(toy_hit(act(home,MUSIC),100,87)==HOME);
    toy_t video=end(act(ask,VIDEO));
    assert(video.fx==PLAY && video.screen==MOVIE && !video.paused);
    assert(toy_hit(video,240,240)==PAUSE && toy_hit(video,72,68)==HOME);
    assert(toy_hit(video,100,389)==IGNORE && toy_hit(video,390,373)==IGNORE);
    assert(toy_hit(act(video,PAUSE),70,55)==HOME);
    assert(toy_hit(act(video,PAUSE),391,385)==IGNORE);
    assert(toy_hit(act(video,PAUSE),71,380)==IGNORE);
    assert(!strcmp(act(end(ask),CLARIFY).prompt,"clarify"));
    for (int action=22;action<=26;action++) {
        if (action==23) continue;
        assert(act(end(ask),action).screen==GALLERY);
        assert(act(end(act(home,MUSIC)),action).screen==GALLERY);
        assert(act(gallery,action).screen==GALLERY);
    }
    toy_t image=toy_select(end(ask),23,0,0,42);
    assert(image.screen==MOVIE && image.photo && image.clip==42 && image.fx==PLAY);
    toy_t recording=toy_select(end(ask),LISTEN,0,0,0x80000001u);
    assert(recording.screen==MESSAGES && recording.fx==PLAY && !recording.reply_turns);
    assert(toy_page(recording)==GALLERY && toy_hit(recording,44,60)==VIDEO);
    toy_t track=toy_select(gallery,MUSIC,0,1,33);
    assert(toy_page(track)==GALLERY && !track.prompt && track.fx==PLAY);
    toy_t paused_track=toy_select(track,MUSIC,0,1,33);
    assert(paused_track.fx==HOLD && paused_track.paused && paused_track.token==track.token);
    assert(toy_select(paused_track,MUSIC,0,1,33).fx==CONTINUE);
    assert(toy_select(end(track),MUSIC,0,1,33).fx==PLAY);
    assert(toy_select(track,LISTEN,0,1,39).fx==PLAY);
    toy_t background=act(track,HOME);
    assert(toy_page(background)==HOUSE && background.fx==IDLE && background.clip==33);
    assert(background.token==track.token && toy_hit(background,240,240)==WAKE);
    assert_asking(act(background,WAKE));
    toy_t next_song=toy_select(background,FINISHED,track.token,0,34);
    assert(toy_page(next_song)==HOUSE && next_song.clip==34 && next_song.fx==PLAY);
    assert(toy_select(next_song,FINISHED,track.token,0,35).clip==34);
    toy_t reopened=act(next_song,BROWSE_MUSIC);
    assert(toy_page(reopened)==GALLERY && reopened.clip==34 && reopened.fx==IDLE);
    assert(end(reopened).ended && end(recording).ended);
    toy_t photo_list=act(background,BROWSE_PHOTOS);
    toy_t still=toy_select(photo_list,PHOTO,0,0,89);
    assert(toy_page(still)==MOVIE && still.photo && still.clip==33 && still.fx==IDLE);
    assert(toy_select(still,NEXT,0,0,90).clip==33);
    assert(toy_page(act(still,BROWSE_PHOTOS))==GALLERY && act(still,BROWSE_PHOTOS).clip==33);
    assert(toy_select(end(ask),23,0,0,0).screen!=MOVIE);
    assert(!strcmp(act(end(ask),NOT_FOUND).prompt,"nomatch"));
    toy_t remote=toy_select(end(ask),VIDEO,0,1,498);
    assert(remote.fx==PLAY && !remote.prompt);
    assert(end(remote).clip==498 && act(end(remote),REPEAT).clip==498);
    assert(act(end(remote),NEXT).clip==0 && act(end(remote),HOME).clip==0);
    toy_t change=toy_select(end(remote),NEXT,0,0,505);
    assert(change.clip==505 && change.fx==PLAY && change.token!=end(remote).token);
    assert(toy_select(change,PREV,0,0,498).clip==498);
    assert(toy_select(change,PREV,0,0,0).fx==IDLE);
    assert(toy_select(change,NEXT,0,0,505).fx==IDLE);
    assert(toy_select(act(change,WAKE),NEXT,0,0,0).mic==PASSIVE);
    for (action_t media=VIDEO;media<=LISTEN;media++) {
        toy_t active=end(act(home,media));
        assert(toy_hit(active,240,240)==PAUSE);
        assert(toy_hit(active,78,389)==IGNORE && toy_hit(active,403,385)==IGNORE);
        assert(toy_hit(act(active,PAUSE),240,240)==RESUME);
    }
    assert(act(video,PREV).track==1 && act(act(video,NEXT),NEXT).track==0);
    assert(act(video,PAUSE).fx==HOLD && act(act(video,PAUSE),RESUME).fx==CONTINUE);
    toy_t cb=act(video,WAKE);
    assert(cb.mic==COMMAND && cb.paused && cb.fx==HOLD);
    assert(act(cb,TIMEOUT).fx==CONTINUE && act(cb,PAUSE).paused);
    assert(act(act(act(video,PAUSE),WAKE),TIMEOUT).paused);
    assert(act(video,REPEAT).fx==PLAY && act(video,HOME).fx==STOP);
    assert(toy_next(video,FINISHED,0,1).screen==MOVIE);
    assert(end(video).ended && act(end(video),RESUME).fx==PLAY);
    toy_t ready=act(home,RECORD);
    assert(ready.mic==MUTE && !ready.saving && toy_hit(ready,370,359)==IGNORE);
    assert(toy_hit(ready,240,221)==START_RECORD && toy_hit(ready,373,221)==START_RECORD);
    assert(toy_hit(ready,240,401)==IGNORE && toy_hit(ready,104,221)==IGNORE);
    assert_stopped(act(ready,toy_hit(ready,55,58)));
    assert(act(ready,FINISH).fx==IDLE && act(ready,RECORD).fx==IDLE);
    assert(toy_next(ready,AUTO_STOP,ready.token,0).fx==IDLE);
    assert(toy_next(ready,SAVED,ready.token,0).fx==IDLE);
    assert(toy_next(ready,EMPTY,ready.token,0).fx==IDLE);
    assert(end(ready).mic==MUTE && end(ready).fx==IDLE);
    toy_t rec=act(ready,toy_hit(ready,240,221));
    assert(rec.fx==CAPTURE && rec.mic==RECORDING && toy_hit(rec,240,221)==FINISH);
    assert(rec.token!=ready.token && toy_hit(rec,240,401)==FINISH);
    assert(act(rec,START_RECORD).fx==IDLE && act(home,START_RECORD).fx==IDLE);
    assert(toy_next(rec,AUTO_STOP,ready.token,0).fx==IDLE);
    assert(toy_hit(rec,125,360)==IGNORE);
    assert(act(rec,WAKE).screen==REC && act(rec,MUSIC).screen==REC);
    assert(act(rec,HOME).screen==HOUSE);
    toy_t save=act(rec,FINISH);
    assert(save.fx==COMMIT && save.mic==MUTE && act(save,FINISH).fx==IDLE);
    assert(toy_hit(save,240,221)==IGNORE && toy_hit(save,240,401)==IGNORE);
    assert(act(save,HOME).screen==REC);
    toy_t empty=toy_next(save,EMPTY,save.token,1);
    assert(empty.screen==NOTICE && !strcmp(empty.prompt,"empty"));
    toy_t replay=toy_next(save,SAVED,save.token,1);
    assert(replay.screen==MESSAGES && end(replay).fx==PLAY && !strcmp(replay.prompt,"replay"));
    assert(toy_next(rec,AUTO_STOP,rec.token,1).fx==COMMIT);
    assert(toy_next(home,LISTEN,0,0).screen==NOTICE);
    assert(end(toy_next(home,MUSIC,0,0)).screen==HOUSE);
    assert(act(home,LISTEN).screen==MESSAGES);
    assert(toy_next(video,FAILED,video.token,0).screen==NOTICE);
    assert(toy_hit(act(home,MUSIC),445,362)==IGNORE);
    assert(toy_hit(ask,240,210)==WAKE);
    assert(toy_hit(save,60,60)==IGNORE && toy_hit(rec,45,300)==IGNORE);
    assert(toy_hit(toy_next(video,FAILED,video.token,0),234,239)==WAKE);
    assert(toy_hit(act(video,PAUSE),240,247)==RESUME && toy_hit(end(video),240,247)==RESUME);
    assert(toy_next(video,PAUSE,0,0).screen==NOTICE);
    assert(toy_next(rec,FAILED,rec.token,1).screen==NOTICE);
    assert(toy_next(video,EMPTY,video.token,1).fx==IDLE);
    assert(act(act(home,MUSIC),PAUSE).fx==IDLE);
    assert(act(act(cb,WAKE),TIMEOUT).fx==CONTINUE);
    assert(toy_hit(home,500,400)==IGNORE && toy_hit(home,-10,23)==IGNORE);
    uint32_t header[]={0x31424444,1,2,40,2,0,0,0,0,0,123};
    library_t lib = {0};
    assert(!library_open(&lib,header,39));
    assert(library_open(&lib,header,sizeof(header)));
    assert(library_count(&lib,2)==1 && library_get(&lib,2,0,NULL).length==2);
    assert(!library_get(&lib,2,1,NULL).data && !library_get(&lib,4,0,"bad").data);
    assert(!library_get(&lib,2,-1,NULL).data && !library_get(&lib,2,0,"absent").data);
    assert(library_get(&lib,2,0,"").length==2);
    assert(!library_open(NULL,header,40) && !library_open(&lib,NULL,40));
    header[2]=5;assert(!library_open(&lib,header,sizeof(header)));
    header[2]=2;header[4]=1;assert(!library_open(&lib,header,sizeof(header)));
    header[3]=52;assert(!library_open(&lib,header,sizeof(header)));
    header[3]=40;
    header[4]=0xffffffff;assert(!library_open(&lib,header,sizeof(header)));
    header[4]=2;header[3]=16;assert(!library_open(&lib,header,sizeof(header)));
    header[1]=80;assert(!library_open(&lib,header,sizeof(header)));
    uint32_t font[]={0x31424444,1,5,40,8,0,0x3432687a,0,0,0,0x34325842,0};
    assert(library_open(&lib,font,sizeof font));
    assert(library_get(&lib,5,0,"zh24").data==(const unsigned char *)(font+10));
    font[10]=0;
    assert(!library_open(&lib,font,sizeof font));
    font[10]=0x34325842;
    font[6]=0;
    assert(!library_open(&lib,font,sizeof font));
    uint32_t lab_pack[54]={0x31424444,1,7,40,176,0,0x62616c,0,0,0,0x3130414c};
    assert(library_open(&lib,lab_pack,sizeof lab_pack));
    assert(library_get(&lib,7,0,"lab").data==(const unsigned char *)(lab_pack+10));
    lab_pack[10]=0;
    assert(!library_open(&lib,lab_pack,sizeof lab_pack));
    lab_pack[10]=0x3130414c;
    lab_pack[6]=0;
    assert(!library_open(&lib,lab_pack,sizeof lab_pack));
    puts("toy transitions, touch and media boundaries PASS");
}

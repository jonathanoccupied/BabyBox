// SPDX-License-Identifier: Apache-2.0
// Uses the host controller and input helpers in test_ui.c.
#pragma once

static void test_recorder_ready(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(40); tap(351,365); tick(300);
    assert(state.screen==REC && state.mic==MUTE && state.fx==STOP && !state.prompt);
    unsigned entry=state.token;
    int count=effects;
    tap(240,401); // The finish button is still hidden.
    drag(221,350);
    input=(input_t){.action=WAKE}; tick(10);
    done(); tick(21000); // A late prompt completion cannot start the recorder.
    assert(effects==count && state.token==entry && !state.saving);
    assert(!visible[GSP_TOY_BIND_FINISH] && !visible[GSP_TOY_BIND_RED]);
    tap(55,58); tick(350);
    assert(state.screen==HOUSE && state.fx==STOP && state.mic==PASSIVE);

    tap(351,365); tick(310);
    count=effects;
    down(240,221); tick(600);
    assert(effects==count && state.mic==MUTE);
    up(240,221);
    assert(effects==count+1 && state.mic==RECORDING && state.fx==CAPTURE);
    assert(visible[GSP_TOY_BIND_FINISH] && visible[GSP_TOY_BIND_RED]);
    tick(649); tap(240,221);
    assert(state.fx==CAPTURE && effects==count+1);
    tick(1); tap(240,221);
    assert(state.saving && state.fx==COMMIT && effects==count+2);
    tick(210); tap(240,221);
    assert(effects==count+2 && !visible[GSP_TOY_BIND_FINISH]);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_interrupted_reply(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(40); tap(240,240); tick(400); done();
    input=(input_t){.action=LISTEN,.clip=0x60000001};
    tick(300);
    unsigned first=state.token;
    tap(240,240);
    assert(state.fx==HOLD && state.mic==COMMAND);
    int count=effects;
    input=(input_t){.action=FAILED,.token=first};
    tick(40);
    assert(effects==count && state.mic==COMMAND);
    input=(input_t){.action=LISTEN,.clip=0x60000002};
    tick(250);
    assert(state.fx==PLAY && state.clip==0x60000002 && state.token!=first);
    count=effects;
    input=(input_t){.action=FINISHED,.token=first};
    tick(40);
    input=(input_t){.action=FAILED,.token=first};
    tick(40);
    assert(effects==count && state.clip==0x60000002);
    input=(input_t){.action=WAKE}; tick(80);
    assert(state.fx==PLAY && state.clip==0x60000002);
    tap(242,239);
    tick(80);
    assert(state.fx==HOLD && state.mic==COMMAND);
    input=(input_t){.action=CLARIFY};
    tick(80);
    assert(state.fx==SAY && !strcmp(state.prompt,"clarify"));
    done();
    input=(input_t){.action=TIMEOUT};
    tick(20);
    assert(state.screen==HOUSE && state.fx==STOP);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static void test_speech_timeout(void)
{
    app_hello_handle_t ui=NULL;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(40); tap(240,240); tick(400); done();
    thinking=true;
    tick(19510);
    assert(state.mic==COMMAND);
    tick(16490);
    assert(state.screen==ASK && state.fx==SAY && !strcmp(state.prompt,"missing"));
    thinking=false; done();
    assert(state.mic==COMMAND);
    preparing=true; tick(19510);
    assert(state.mic==COMMAND);
    tick(16490);
    assert(state.fx==SAY && !strcmp(state.prompt,"missing"));
    preparing=false; done();
    assert(state.screen==HOUSE && state.fx==STOP && state.mic==PASSIVE);
    int count=effects;
    tick(19510); tick(19510);
    assert(effects==count);
    tap(240,240); tick(400); done();
    tick(19510); // No evidence of an active network job.
    assert(state.fx==SAY && !strcmp(state.prompt,"missing"));
    done();
    input=(input_t){.action=TIMEOUT};
    tick(10);
    assert(state.screen==HOUSE && state.fx==STOP && state.mic==PASSIVE);
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

static unsigned last_volume, volume_calls;
static bool volume_error;
bool port_set_volume(unsigned level)
{
    assert(level>=1 && level<=85);
    last_volume=level;
    volume_calls++;
    return !volume_error;
}

static void speak(int command,unsigned clip)
{
    input=(input_t){.action=(action_t)command,.clip=clip};
    tick(30);
    tick(300);
}

static void test_voice_tools(void)
{
    app_hello_handle_t ui=NULL;
    audio_count=4;
    photo_count=5;
    recordings=2;
    assert(app_hello_create(&now,&ui)==ESP_GSP_OK);
    tick(1); tap(240,240); tick(320); done();
    speak(22,0);
    assert(state.screen==GALLERY && line(170)==101);
    speak(24,0);
    assert(state.screen==GALLERY); check_rows();
    speak(26,0);
    assert(state.screen==GALLERY && line(170)==23001);
    speak(23,23001);
    assert(state.screen==MOVIE && state.photo && state.fx==PLAY && state.clip==23001);
    speak(WAKE,0);
    speak(25,0);
    assert(state.screen==GALLERY); check_rows();
    sideways(10,210); speak(WAKE,0); done();
    speak(LISTEN,0x80000002u);
    assert(state.screen==MESSAGES && state.fx==PLAY && state.clip==0x80000002u);
    speak(WAKE,0);
    assert(state.fx==PLAY && state.clip==0x80000002u);
    tap(218,72); tick(250);
    assert(state.paused);
    sideways(10,210);
    speak(WAKE,0); done();
    speak(27,85);
    assert(last_volume==85 && volume_calls==1 && state.fx==SAY);
    done(); speak(27,1);
    assert(state.screen==ASK && last_volume==1 && volume_calls==2);
    done(); speak(28,0);
    assert(state.screen==HOUSE && state.fx==STOP && state.mic==PASSIVE);
    int count=effects;
    tick(19510); tick(19510);
    assert(effects==count && visible[GSP_TOY_BIND_HOME] && !visible[GSP_TOY_BIND_QUESTION]);
    speak(WAKE,0); done();
    speak(29,0);
    assert(state.screen==ASK && state.fx==SAY && !strcmp(state.prompt,"missing"));
    done();
    speak(27,42);
    assert(state.screen==ASK && state.fx==SAY && last_volume==42 && volume_calls==3);
    done();
    assert(state.mic==COMMAND);
    speak(27,86);
    assert(volume_calls==3 && !strcmp(state.prompt,"missing"));
    done(); speak(27,0);
    assert(volume_calls==3 && !strcmp(state.prompt,"missing"));
    done(); assert(state.screen==HOUSE);
    speak(WAKE,0);
    volume_error=true;
    done(); speak(27,40);
    assert(volume_calls==4 && !strcmp(state.prompt,"missing"));
    volume_error=false;
    done(); speak(LISTEN,0x80000003u);
    assert(state.fx==SAY && !strcmp(state.prompt,"nomatch"));
    done(); speak(WAKE,0); done();
    speak(23,23002);
    assert(state.screen==MOVIE && state.photo && state.clip==23002 && state.fx==PLAY);
    audio_count=photo_count=recordings=0;
    assert(app_hello_destroy(&ui)==ESP_GSP_OK);
}

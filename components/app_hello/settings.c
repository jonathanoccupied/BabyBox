// SPDX-License-Identifier: Apache-2.0
#include "settings.h"
#include "toy.h"
#include <stdio.h>

enum { NONE, BACK, NETWORK, SOUND, LIGHT, TIMER, CANCEL, SWITCH };
enum { LEFT=128, RIGHT=354 };

static int target(bool wifi,int x,int y)
{
    if (!toy_on_panel(x,y)) return NONE;
    if (x<106 && y<100) return BACK;
    if (wifi) {
        if (y<362 || y>446) return NONE;
        if (x>=30 && x<180) return CANCEL;
        return x>=192 && x<=450 ? SWITCH : NONE;
    }
    if (x<20 || x>460) return NONE;
    if (y>=103 && y<184) return NETWORK;
    if (y>=192 && y<270 && x>=94 && x<393) return SOUND;
    if (y>=274 && y<352 && x>=94 && x<393) return LIGHT;
    return y>=361 && y<450 ? TIMER : NONE;
}

static void slide(settings_t *s,int x,bool save)
{
    if (x<LEFT) x=LEFT;
    if (x>RIGHT) x=RIGHT;
    int low=s->target==SOUND ? 1 : 20;
    int high=s->target==SOUND ? 85 : 100;
    int value=low+((x-LEFT)*(high-low)+(RIGHT-LEFT)/2)/(RIGHT-LEFT);
    int *out=s->target==SOUND ? &s->value.volume : &s->value.brightness;
    if (value==*out && !save) return;
    *out=value;
    s->error=!prefs_apply(s->value,save);
}

static int next_delay(int old)
{
    switch (old) {
    case 0: return 30;
    case 30: return 60;
    case 60: return 180;
    default: return 0;
    }
}

bool settings_contact(settings_t *s,int x,int y,bool pressed)
{
    int hit=target(s->wifi,x,y);
    if (pressed && !s->target) s->target=hit ? hit : -1;
    int action=s->target;
    bool slider=action==SOUND || action==LIGHT;
    if (slider) {
        if (toy_on_panel(x,y)) slide(s,x,!pressed);
        else if (!pressed) s->error=!prefs_apply(s->value,true);
    } else if (pressed && hit!=action) s->target=-1;
    if (pressed) return slider;
    s->target=NONE;
    if (slider || hit!=action || !hit) return slider;
    s->error=false;
    switch (action) {
    case BACK:
        if (!s->wifi) s->visible=false;
        s->wifi=false;
        break;
    case CANCEL: s->wifi=false; break;
    case NETWORK: s->wifi=true; break;
    case SWITCH: s->error=!prefs_network(); break;
    case TIMER:
        s->value.timeout=next_delay(s->value.timeout);
        s->error=!prefs_apply(s->value,true);
        break;
    }
    return true;
}

bool settings_wake(settings_t *s,unsigned now)
{
    s->activity=now;
    if (!s->asleep) return false;
    s->asleep=!prefs_display(true);
    return true;
}

void settings_idle(settings_t *s,unsigned now,bool busy)
{
    if (busy) {
        settings_wake(s,now);
    } else if (!s->asleep && s->value.timeout>0 && now-s->activity>=s->value.timeout*1000u) {
        s->asleep=prefs_display(false);
        s->activity=now;
    }
}

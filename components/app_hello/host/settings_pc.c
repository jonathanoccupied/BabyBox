// SPDX-License-Identifier: Apache-2.0
#include "settings.h"
#include "port.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <string.h>

static preferences_t saved={80,65,60};
static int lean;
static unsigned sequence,pulse_sequence;
static bool enabled;
static motion_sample_t sample;
preferences_t prefs_load(void) { return saved; }
bool prefs_apply(preferences_t p,bool save)
{
    if (!port_set_volume(p.volume)) return false;
    if (save) saved=p;
    return true;
}
bool prefs_online(void) { return true; }
bool prefs_network(void) { return false; }
bool prefs_display(bool on) { (void)on; return true; }
bool prefs_discharging(void) { return false; }
void prefs_shutdown(void) { /* A simulator never powers off its host. */ }
unsigned prefs_seed(void) { return 0; }
int prefs_tilt(bool active)
{
    enabled=active;
    if (!active) sample.pulse=false;
    return active ? lean : 0;
}

motion_sample_t prefs_motion(bool compass_active)
{
    motion_sample_t m=enabled ? sample : (motion_sample_t){0};
    sample.pulse=false;
    if (!compass_active) m.compass=0;
    return m;
}

// Legacy: keySerial roll. Extended: keySerial roll pitch turn compass pulseSerial.
// A malformed or partially written fixture must not replay the previous motion.
static bool read_fixture(const char *line)
{
    lean=0;
    sample=(motion_sample_t){0};
    long values[6]={0};
    int n=0;
    while (*line) {
        if (isspace((unsigned char)*line)) { line++; continue; }
        if (n==6) return false;
        char *end=NULL;
        errno=0;
        long v=strtol(line,&end,10);
        if (errno || line==end || (*end && !isspace((unsigned char)*end))) return false;
        if ((n==0 || n==5) ? (v<0 || (unsigned long)v>UINT_MAX) : (v< -100 || v>100))
            return false;
        values[n++]=v;
        line=end;
    }
    if (n!=2 && n!=6) return false;
    lean=(int)values[1];
    if (n==6) {
        sample=(motion_sample_t){values[2],values[3],values[4],pulse_sequence!=values[5]};
        pulse_sequence=(unsigned)values[5];
    }
    if (sequence==values[0]) return false;
    sequence=(unsigned)values[0];
    return true;
}

// The simulator only reads a local fixture. No credentials or recovery calls.
bool prefs_key(void)
{
    const char *name=getenv("BABYBOX_SIM_INPUT");
    if (!name || !*name) return false;
    FILE *f=fopen(name,"r");
    if (!f) return read_fixture("");
    char line[96];
    size_t n=fread(line,1,sizeof line-1,f);
    bool valid=n<sizeof line-1 && !ferror(f) && !memchr(line,0,n);
    fclose(f);
    line[n]=0;
    return read_fixture(valid ? line : "");
}

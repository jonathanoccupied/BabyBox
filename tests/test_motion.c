// SPDX-License-Identifier: Apache-2.0
#define _POSIX_C_SOURCE 200809L
#include "motion.h"
#include <unistd.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "host/settings_pc.c"
bool port_set_volume(unsigned volume) { return volume>0; }

static void check_simulator(void)
{
    assert(!read_fixture("0 -75\n"));
    assert(prefs_tilt(true)==-75);
    assert(read_fixture("1 22 -34 55 67 1\n"));
    assert(prefs_tilt(true)==22);
    motion_sample_t m=prefs_motion(true);
    assert(m.pitch==-34 && m.turn==55 && m.compass==67 && m.pulse);
    assert(!prefs_motion(true).pulse);
    assert(!read_fixture("1 55 -34 55 67 1\n"));
    assert(prefs_tilt(true)==55 && !prefs_motion(true).pulse);
    assert(!prefs_motion(false).compass);
    assert(!read_fixture("1 0 0 0 -100 2"));
    assert(!prefs_tilt(false));
    m=prefs_motion(true);
    assert(!m.pitch && !m.turn && !m.compass && !m.pulse);
    assert(!read_fixture("1 0 0 0 -100 2"));
    prefs_tilt(true);
    assert(!prefs_motion(true).pulse);
    assert(!read_fixture("1 -100 100 0 -100 3"));
    assert(prefs_tilt(true)==-100 && prefs_motion(true).pulse);
    assert(!read_fixture("1 22"));
    assert(prefs_tilt(true)==22 && !prefs_motion(true).pitch);
    static const char *invalid[]={"","0","3 101","2 -100 45","2 0 0 0 0 -1",
        "2 0 0 0 0 0 extra","2 0 0 101 0 1","2 5 0 0 -101 2","2 -5x",
        "2 20 0 0 0 4294967296","-2 4","999999999999999999999 0"};
    for (unsigned i=0;i<sizeof invalid/sizeof *invalid;i++) {
        assert(!read_fixture(invalid[i]));
        assert(!prefs_tilt(true) && !prefs_motion(true).pulse);
    }
    assert(read_fixture("2 8"));
}

static void check_fixture_file(void)
{
    char path[]="build-tests/sim-motion-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0 && !setenv("BABYBOX_SIM_INPUT",path,1));
    const char *input="3 19 21 -80 99 4\n";
    assert(write(fd,input,strlen(input))==(ssize_t)strlen(input));
    assert(prefs_key() && prefs_tilt(true)==19);
    motion_sample_t m=prefs_motion(true);
    assert(m.pitch==21 && m.turn==-80 && m.compass==99 && m.pulse);
    assert(!prefs_key() && !prefs_motion(true).pulse);
    assert(write(fd,"\0",1)==1 && !close(fd));
    assert(!prefs_key() && !prefs_tilt(true));
    assert(!unlink(path) && !prefs_key() && !prefs_tilt(true));
    assert(!unsetenv("BABYBOX_SIM_INPUT") && !prefs_key());
}

static void check_filter(void)
{
    pulse_t pulse={0};
    for (int i=0;i<12;i++) assert(!motion_pulse(&pulse,0,0,1,20));
    assert(!motion_pulse(&pulse,.6f,.8f,0,20)); // Tilt without acceleration.
    assert(motion_pulse(&pulse,0,0,1.32f,20));
    for (int i=0;i<10;i++) assert(!motion_pulse(&pulse,0,0,i%2 ? 1.32f : 1,20));
    for (int i=0;i<15;i++) assert(!motion_pulse(&pulse,0,0,1,20));
    assert(motion_pulse(&pulse,0,0,.72f,20));
    for (int i=0;i<8;i++) assert(!motion_pulse(&pulse,0,0,1,20));
    // A second movement inside the cooldown must not fire when held.
    for (int i=0;i<20;i++) assert(!motion_pulse(&pulse,0,0,.7f,20));
    assert(!motion_pulse(&pulse,0,0,NAN,20));
    assert(!motion_pulse(&pulse,0,0,1.3f,20));
    assert(!motion_pulse(&pulse,0,0,1,200));
    assert(!motion_turn(INFINITY) && !motion_turn(-3));
    assert(motion_turn(110)==-100 && motion_turn(-110)==100);
    assert(motion_turn(-48)>53 && motion_turn(48)<-53);

    heading_t h={0};
    assert(!motion_heading(&h,0,0) && !motion_heading(&h,NAN,10));
    assert(!motion_heading(&h,-40,1)); // Cross the -pi / pi boundary.
    assert(!motion_heading(&h,-40,-1));
    assert(motion_heading(&h,-36,-19)>53);
    assert(motion_heading(&h,-36,19)<-53);
    assert(!motion_heading(&h,-32768,0));
    assert(!motion_heading(&h,400,500));
}

int main(void)
{
    roll_t roll={0};
    for (int i=0;i<14;i++) assert(!roll_update(&roll,.21f,0,20));
    for (int i=0;i<50;i++) assert(!roll_update(&roll,.22f,1,20));
    assert(roll_update(&roll,.15f,180,20)>0);
    for (int i=0;i<20;i++) roll_update(&roll,-.25f,0,20);
    assert(roll.lean==100);
    for (int i=0;i<30;i++) roll_update(&roll,.56f,0,20);
    assert(roll.lean<=-95);
    for (int i=0;i<35;i++) roll_update(&roll,.22f,0,20);
    assert(!roll.lean);
    assert(!roll_update(&roll,NAN,0,20));
    assert(!roll_update(&roll,3.4f,INFINITY,20));
    assert(!roll_update(&roll,1.0f,165,300));
    assert(!roll_update(&roll,0,0,0));
    check_filter();
    check_simulator();
    check_fixture_file();
    puts("Relative tilt, turn, magnetic heading, pulse debounce and simulator input PASS");
}

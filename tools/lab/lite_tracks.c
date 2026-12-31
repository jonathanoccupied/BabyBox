// SPDX-License-Identifier: Apache-2.0
// Export display keyframes from the device's first slope, no tilt or push.
// Build from root. See docs/CLOUDFLARE.md for the verification command.
#include "physics.h"
#include "levels.h"
#include <assert.h>
#include <stdio.h>

// Only shadow puzzles need this hook. Fail if the slope ever depends on it.
void lab_match(lab_t *s) {
    (void)s;
    assert(0 && "unexpected shadow puzzle");
}

static void emit(int start) {
    lab_t ball = {.page = LAB_BALL, .level = 1};
    lab_set_ball(&ball, start);
    ball.active = true;
    printf("{\"start\":%d,\"frames\":[", start);
    int event = -1;
    while (ball.active && ball.elapsed_ms < 8000) {
        if (ball.elapsed_ms % 50 == 0)
            printf("%s[%.1f,%.1f]", ball.elapsed_ms ? "," : "", ball.x, ball.y);
        lab_cue_t cue = lab_step(&ball);
        if (cue == LAB_DING || cue == LAB_HIGHER)
            event = ball.elapsed_ms;
    }
    assert(event > 0 && ball.peak_x > LAB_PIVOT && !ball.active);
    assert(start != LAB_START || ball.rang);
    assert(start != LAB_LOW || !ball.rang);
    printf(",[%.1f,%.1f]],\"end\":%u,\"event\":%d,\"hit\":%d,\"peak\":[%.1f,%.1f]}",
           ball.x, ball.y, ball.elapsed_ms, event, ball.rang, ball.peak_x, ball.peak_y);
}

int main(void) {
    printf("{\"track\":[");
    for (int x = 45; x <= 445; x += 2)
        printf("%s[%d,%.2f]", x == 45 ? "" : ",", x, lab_track_y(x));
    printf("],\"runs\":[\n");
    for (int start = LAB_START; start <= 211; start++) {
        if (start != LAB_START) printf(",\n");
        emit(start);
    }
    printf("\n]}\n");
    return 0;
}

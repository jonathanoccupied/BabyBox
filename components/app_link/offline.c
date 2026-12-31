// SPDX-License-Identifier: Apache-2.0
#include "app_link.h"

void app_link_start(void) {}
void app_link_on_reply_start(void (*notify)(void)) { (void)notify; }
bool app_link_online(void) { return false; }
int app_link_recognize(const int16_t *samples, size_t count, unsigned *clip)
{
    (void)samples;
    (void)count;
    if (clip) *clip = 0;
    return 0;
}
bool app_link_open(unsigned clip) { (void)clip; return false; }
bool app_link_open_music(unsigned clip, unsigned start_ms, unsigned *skipped_ms)
{
    (void)clip;
    (void)start_ms;
    if (skipped_ms) *skipped_ms=0;
    return false;
}
int app_link_read(void *dst, size_t bytes) { (void)dst; (void)bytes; return -1; }
void app_link_close(void) {}

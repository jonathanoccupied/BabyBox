// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include "app_link.h"

static void unexpected_reply(void) { assert(false); }

int main(void)
{
    unsigned clip = 7;
    int16_t frame[8] = {0};
    app_link_on_reply_start(unexpected_reply);
    app_link_start();
    assert(!app_link_online() && !app_link_open(3));
    unsigned skipped=77;
    assert(!app_link_open_music(3, 1800, &skipped) && !skipped);
    assert(!app_link_open_music(3, 1800, NULL));
    assert(!app_link_recognize(frame, 8, &clip) && !clip);
    assert(app_link_read(frame, sizeof(frame)) == -1);
    app_link_close();
    return 0;
}

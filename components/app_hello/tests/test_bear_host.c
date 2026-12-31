// SPDX-License-Identifier: Apache-2.0
#include "bear_image.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned distance(const uint16_t *a, const uint16_t *b)
{
    unsigned delta = 0;
    for (unsigned i = 0; i < BEAR_PIXELS; ++i) {
        delta += abs((a[i] >> 11) - (b[i] >> 11));
        delta += abs(((a[i] >> 5) & 63) - ((b[i] >> 5) & 63));
        delta += abs((a[i] & 31) - (b[i] & 31));
    }
    return delta;
}

static void movement(unsigned start, unsigned first, unsigned end)
{
    // Keep independent copies because the decoder only lends one image.
    static uint16_t poses[10][BEAR_PIXELS];
    unsigned direct = 0, largest = 0;
    for (unsigned i = 0; i <= 9; ++i) {
        unsigned index = i == 0 ? start : i == 9 ? end : first + i - 1;
        const uint16_t *pixels = bear_image(index);
        assert(pixels);
        memcpy(poses[i], pixels, sizeof poses[i]);
        if (i) {
            unsigned step = distance(poses[i - 1], poses[i]);
            assert(step != 0);
            if (step > largest) largest = step;
        }
    }
    direct = distance(poses[0], poses[9]);
    assert(direct && largest < direct);
    for (int i = 8; i >= 1; --i) {
        const uint16_t *pixels = bear_image(first + i - 1);
        assert(pixels && !memcmp(poses[i], pixels, sizeof poses[i]));
    }
    printf("RGB565 %u -> %u: largest step %.1f%% of direct change, identical reverse frames PASS\n",
           start, end, 100.0 * largest / direct);
}

int main(int argc, char **argv)
{
    (void)argv;
    assert(BEAR_COUNT == 48 && !bear_image(48) && !bear_image(UINT32_MAX));
    const uint16_t *rgb = bear_image(0);
    assert(rgb && rgb == bear_image(0));
    if (argc == 1) {
        assert((rgb[10 * 480 + 11] & 0xf800) == 0xf800 && (rgb[10 * 480 + 11] & 31) < 2);
        assert((rgb[479 * 480 + 7] & 31) == 31 && (rgb[479 * 480 + 7] & 0xf800) == 0);
        assert(!bear_image(1) && !bear_image(2) && !bear_image(3));
        puts("ImageIO 480x480 native RGB565, orientation and invalid inputs PASS");
        return 0;
    }
    for (unsigned i = 0; i < BEAR_COUNT; ++i) {
        rgb = bear_image(i);
        assert(rgb && rgb == bear_image(i));
        size_t nonflat = 0;
        for (unsigned n = 1; n < 480 * 480; ++n) nonflat += rgb[n] != rgb[0];
        assert(nonflat > 480);
    }
    puts("All 48 rendered bear poses decode as full 480x480 images PASS");
    movement(0, 24, 8);
    movement(8, 32, 18);
    movement(18, 40, 0);
    return 0;
}

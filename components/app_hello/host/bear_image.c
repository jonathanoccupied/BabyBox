// SPDX-License-Identifier: Apache-2.0
#include "bear_image.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <stdbool.h>
#include <stdio.h>

static bool decode(unsigned index, uint16_t *pixels)
{
    char path[sizeof(BEAR_FRAME_DIR) + 8];
    int len = snprintf(path, sizeof path, BEAR_FRAME_DIR "/%02u.jpg", index);
    if (len <= 0 || len >= (int)sizeof path) return false;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, len, false);
    if (!url) return false;
    CGImageSourceRef source = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (!source) return false;
    CGImageRef image = CGImageSourceCreateImageAtIndex(source, 0, NULL);
    CFRelease(source);
    if (!image) return false;
    CGContextRef context = NULL;
    if (CGImageGetWidth(image) == BEAR_SIDE && CGImageGetHeight(image) == BEAR_SIDE) {
        CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        if (rgb) {
            context = CGBitmapContextCreate(NULL, BEAR_SIDE, BEAR_SIDE, 8, BEAR_SIDE * 4,
                                            rgb, kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big);
            CGColorSpaceRelease(rgb);
        }
    }
    if (context) CGContextDrawImage(context, CGRectMake(0, 0, BEAR_SIDE, BEAR_SIDE), image);
    CGImageRelease(image);
    if (!context) return false;
    const uint8_t *row = CGBitmapContextGetData(context);
    bool ok = row != NULL;
    if (ok) {
        for (size_t i = 0; i < BEAR_PIXELS; ++i) {
            const uint8_t *p = row + i * 4;
            pixels[i] = (uint16_t)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | (p[2] >> 3));
        }
    }
    CGContextRelease(context);
    return ok;
}

const uint16_t *bear_image(unsigned index)
{
    enum { SLOTS = 6 };
    static struct {
        uint16_t pixels[BEAR_PIXELS];
        unsigned tag, used;
    } cache[SLOTS];
    static unsigned clock;
    if (index >= BEAR_COUNT) return NULL;
    unsigned slot = 0;
    for (unsigned i = 0; i < SLOTS; ++i) {
        if (cache[i].tag == index + 1) {
            cache[i].used = ++clock;
            return cache[i].pixels;
        }
        if (cache[i].used < cache[slot].used) slot = i;
    }
    if (!decode(index, cache[slot].pixels)) return NULL;
    cache[slot].used = ++clock;
    cache[slot].tag = index + 1;
    return cache[slot].pixels;
}

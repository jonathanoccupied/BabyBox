// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>

enum { BEAR_COUNT = 48, BEAR_SIDE = 480, BEAR_PIXELS = BEAR_SIDE * BEAR_SIDE };

// 0..23 are poses. Three reversible eight-frame transitions connect
// speaking to listening, listening to thinking, then thinking to speaking.
// UI task only. Borrow a row-major native RGB565 frame (0..47) until the
// next successful call. NULL preserves the previous image. Retry later if a
// cold frame is still decoding or there is not enough memory for a new pose.
const uint16_t *bear_image(unsigned index);

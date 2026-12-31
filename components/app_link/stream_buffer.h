// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>

// Single consumer, one live connection. On false, receive has never run and
// the caller may read synchronously. On true, only the producer may call
// receive until stop returns. receive must have a bounded socket timeout.
bool stream_buffer_start(int (*receive)(void *, size_t));

// For NAND use 16 KiB file reads. Prime 32 KiB or 80 ms instead of waiting
// for a full network prefill at each swipe. Same join and fallback rules.
bool stream_buffer_start_local(int (*receive)(void *, size_t));

// Network first read prefetches 64 KiB, up to 120 ms or EOF. Total read deadline
// 1.8 s. Returns 1..4096 bytes, 0 at complete EOF, or -1 on failure.
int stream_buffer_read(void *dst, size_t bytes);

// Join any in-flight receive before closing or replacing the caller's file/socket.
void stream_buffer_stop(void);

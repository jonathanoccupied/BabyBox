// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>

// Sole sync worker. Hold across mount (including the helper), HTTP and
// filesystem updates. Only the worker publishes whether checkpoints exist.
bool sync_worker_begin(void);
void sync_worker_end(bool disk);

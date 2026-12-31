#pragma once

#include <stdbool.h>
#include <stddef.h>

/**
 * Called by the single cache worker. The first call probes the existing Vibe
 * volume, then owns /nand for the app lifetime. Later calls refresh capacity
 * (may scan the entire filesystem). Failure leaves both outputs zero and
 * disables caching; never retry a failed mount until reboot.
 */
bool nand_mount_existing(size_t *total_bytes, size_t *free_bytes);

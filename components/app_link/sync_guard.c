// SPDX-License-Identifier: Apache-2.0
#include "sync_guard.h"
#include "app_link.h"
#include "link_internal.h"
#include "nand_mount.h"
#include <stdatomic.h>

enum { IDLE, WORKING, STOPPING };
static atomic_int owner;
static bool checkpoints; // protected by owner

static bool acquire(int next)
{
    int expected=IDLE;
    return atomic_compare_exchange_strong(&owner,&expected,next);
}

bool sync_worker_begin(void)
{
    return acquire(WORKING);
}

void sync_worker_end(bool disk)
{
    checkpoints=disk;
    atomic_store(&owner,IDLE);
}

// The render task is also the sole producer of learning results. Once it
// has the gate, neither the outbox nor its staging queue can change.
bool app_link_begin_shutdown(void)
{
    if (!acquire(STOPPING)) return false;
    bool pending=link_key_hex()[0] && !learning_shutdown_ready(checkpoints);
    if (!pending && nand_shutdown_hold()) return true;
    atomic_store(&owner,IDLE);
    return false;
}

void app_link_cancel_shutdown(void)
{
    nand_shutdown_release();
    atomic_store(&owner,IDLE);
}

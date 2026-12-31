// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>

// Sync worker only. A file is published only after all packet boundaries match.
bool media_persist(const char *path,const char *asset,size_t size);

// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <pthread.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

typedef pthread_mutex_t *SemaphoreHandle_t;
#define portMAX_DELAY 0
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define xSemaphoreTake(m, wait) (pthread_mutex_lock(m) == 0)
#define xSemaphoreGive(m) (pthread_mutex_unlock(m) == 0)
#define vSemaphoreDelete(m) ((void)(m))
SemaphoreHandle_t xSemaphoreCreateMutex(void);
void *heap_caps_malloc(size_t bytes, unsigned caps);
#define heap_caps_free free
int mock_fsync(int fd);
FILE *mock_fopen(const char *path, const char *mode);
int mock_rename(const char *from, const char *to);
size_t mock_fwrite(const void *p, size_t size, size_t count, FILE *out);
ssize_t mock_read(int fd, void *dst, size_t count);
int mock_open(const char *path, int flags);
#ifndef TEST_STORE_MAIN
#define fsync mock_fsync
#define fopen mock_fopen
#define rename mock_rename
#define fwrite mock_fwrite
#define read mock_read
#define open mock_open
#endif

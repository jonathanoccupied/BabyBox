// SPDX-License-Identifier: Apache-2.0
#include "stream_buffer.h"
#include "test_buffer_sdk.h"

#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { BLOCK = 4096, MIN_FILL = 160 * 1024 };
struct semaphore {
    pthread_mutex_t mutex;
    pthread_cond_t event;
    bool ready;
};
struct task {
    void (*fn)(void *);
    void *arg;
    pthread_t tid;
};

static unsigned semaphores, buffers, tasks;
static unsigned fail_semaphore;
static bool fail_task;
static size_t memory_limit = 512 * 1024, capacity;
static atomic_uint log_count, calls, active;
static atomic_size_t position;
static size_t total, step, slow_at;
static unsigned delay_ms;
static int final;

int64_t esp_timer_get_time(void)
{
    struct timespec time;
    assert(!clock_gettime(CLOCK_MONOTONIC, &time));
    return (int64_t)time.tv_sec * 1000000 + time.tv_nsec / 1000;
}

static void msleep(unsigned ms)
{
    struct timespec time = {ms / 1000, (ms % 1000) * 1000000};
    while (nanosleep(&time, &time) == -1 && errno == EINTR) {}
}

void log_test(const char *tag, const char *format, ...)
{
    assert(tag && format);
    atomic_fetch_add(&log_count, 1);
}

void *heap_caps_malloc(size_t size, unsigned caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (size > memory_limit) return NULL;
    buffers++;
    capacity = size;
    return malloc(size);
}

void heap_caps_free(void *ptr)
{
    if (ptr) {
        assert(!tasks && !atomic_load(&active) && buffers > 0);
        buffers--;
        free(ptr);
    }
}

SemaphoreHandle_t xSemaphoreCreateBinary(void)
{
    if (fail_semaphore && --fail_semaphore == 0) return NULL;
    SemaphoreHandle_t sem = calloc(1, sizeof(*sem));
    assert(sem && !pthread_mutex_init(&sem->mutex,NULL) && !pthread_cond_init(&sem->event,NULL));
    semaphores++;
    return sem;
}

int xSemaphoreTake(SemaphoreHandle_t sem, TickType_t ticks)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += ticks / 1000;
    until.tv_nsec += (long)(ticks % 1000) * 1000000;
    until.tv_sec += until.tv_nsec / 1000000000;
    until.tv_nsec %= 1000000000;
    pthread_mutex_lock(&sem->mutex);
    while (!sem->ready) {
        int rc = ticks == portMAX_DELAY ? pthread_cond_wait(&sem->event,&sem->mutex) :
                 pthread_cond_timedwait(&sem->event,&sem->mutex,&until);
        if (rc == ETIMEDOUT) break;
        assert(!rc);
    }
    int result = sem->ready;
    sem->ready = false;
    pthread_mutex_unlock(&sem->mutex);
    return result;
}

int xSemaphoreGive(SemaphoreHandle_t sem)
{
    pthread_mutex_lock(&sem->mutex);
    int result = !sem->ready;
    sem->ready = true;
    pthread_cond_signal(&sem->event);
    pthread_mutex_unlock(&sem->mutex);
    return result;
}

void vSemaphoreDelete(SemaphoreHandle_t sem)
{
    assert(!tasks && semaphores > 0);
    assert(!pthread_cond_destroy(&sem->event) && !pthread_mutex_destroy(&sem->mutex));
    semaphores--;
    free(sem);
}

static void *task_main(void *pointer)
{
    TaskHandle_t task = pointer;
    task->fn(task->arg);
    return NULL;
}

int xTaskCreateWithCaps(void (*fn)(void *), const char *name, unsigned stack, void *arg,
                        unsigned priority, TaskHandle_t *out, unsigned caps)
{
    assert(name && stack >= 8192 && priority && caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (fail_task) return 0;
    assert(!tasks);
    TaskHandle_t t = malloc(sizeof(*t));
    *t = (struct task){.fn=fn,.arg=arg};
    *out = t;
    tasks++;
    assert(!pthread_create(&t->tid, NULL, task_main, t));
    return pdPASS;
}

void vTaskSuspend(TaskHandle_t task)
{
    assert(!task);
    pthread_exit(NULL);
}

void vTaskDeleteWithCaps(TaskHandle_t task)
{
    assert(task && tasks == 1);
    assert(!pthread_join(task->tid, NULL));
    tasks--;
    free(task);
}

static uint8_t pattern(size_t pos)
{
    return (uint8_t)(pos * 17 + pos / 251);
}

static int read_mock(void *output, size_t bytes)
{
    assert(!atomic_exchange(&active,1));
    assert(output && bytes);
    size_t pos = atomic_load(&position);
    atomic_fetch_add(&calls,1);
    if (delay_ms && pos >= slow_at) msleep(delay_ms);
    size_t n = bytes > step ? step : bytes;
    if (n > total - pos) n = total - pos;
    for (size_t i=0; i<n; i++) ((uint8_t *)output)[i] = pattern(pos+i);
    atomic_store(&position,pos+n);
    atomic_store(&active,0);
    return n ? (int)n : final;
}

static int receive(void *output, size_t bytes)
{
    assert(bytes <= BLOCK);
    return read_mock(output,bytes);
}

static void configure(size_t size, size_t chunk)
{
    assert(!tasks && !semaphores && !buffers);
    atomic_store(&position,0);
    atomic_store(&calls,0);
    total = size;
    step = chunk;
    delay_ms = 0;
    slow_at = 0;
    final = 0;
}

static void stop(void)
{
    stream_buffer_stop();
    stream_buffer_stop();
    assert(!tasks && !semaphores && !buffers && !atomic_load(&active));
    char unused;
    assert(stream_buffer_read(&unused,1) == -1);
}

static void verify(size_t offset)
{
    uint8_t data[8192];
    const size_t sizes[] = {1, 4, 800, 4095, 2, 8192, 3999};
    for (unsigned i=0; offset<total; i++) {
        size_t request = sizes[i % (sizeof sizes/sizeof(*sizes))];
        int n = stream_buffer_read(data,request);
        assert(n > 0 && n <= BLOCK && (size_t)n <= request && (size_t)n <= total-offset);
        for (int j=0;j<n;j++) assert(data[j] == pattern(offset+(size_t)j));
        offset += (size_t)n;
    }
    assert(stream_buffer_read(data,1)==0);
    assert(stream_buffer_read(data,1)==0);
    stop();
}

static void test_start_rollback(void)
{
    configure(1523, 47);
    assert(!stream_buffer_start(NULL));
    memory_limit = 255*1024;
    assert(!stream_buffer_start(receive));
    memory_limit = 512*1024;
    for (int i=1;i<=3;i++) {
        fail_semaphore = i;
        assert(!stream_buffer_start(receive));
        stop();
    }
    fail_task = true;
    assert(!stream_buffer_start(receive));
    stop();
    assert(!atomic_load(&calls));
    fail_task = false;
    memory_limit=256*1024;
    assert(stream_buffer_start(receive) && capacity==256*1024);
    verify(0);
    memory_limit=512*1024;
}

static void test_eof_and_errors(void)
{
    const size_t sizes[] = {0,1,2,4095,4096,4097,MIN_FILL-1,MIN_FILL,MIN_FILL+1};
    for (size_t i=0;i<sizeof sizes/sizeof(*sizes);i++) {
        configure(sizes[i],113);
        assert(stream_buffer_start(receive));
        verify(0);
    }
    uint8_t dst[16];
    for (int i=0;i<2;i++) {
        configure(61,7);
        final=i ? BLOCK+1 : -1;
        assert(stream_buffer_start(receive));
        assert(!stream_buffer_start(receive));
        assert(stream_buffer_read(NULL,1)==-1 && stream_buffer_read(dst,0)==-1);
        assert(stream_buffer_read(dst,sizeof dst)==-1);
        assert(stream_buffer_read(dst,sizeof dst)==-1);
        stop();
    }
}

static void test_prefill_and_pause(void)
{
    configure(2234567, 3401);
    assert(stream_buffer_start(receive));
    assert(capacity>=256*1024 && capacity<=512*1024);
    uint8_t first[4];
    assert(stream_buffer_read(first,sizeof first)==4);
    assert(atomic_load(&position)>=MIN_FILL);
    for (unsigned i=0;i<4;i++) assert(first[i]==pattern(i));
    for(unsigned i=0;i<1000 && atomic_load(&position)<capacity-BLOCK+4;i++) msleep(1);
    unsigned at_pause=atomic_load(&calls);
    assert(atomic_load(&position)>=capacity-BLOCK+4 && atomic_load(&position)<=capacity+4);
    msleep(25);
    assert(atomic_load(&calls)==at_pause);
    verify(4);
}

static void test_slow_source(void)
{
    configure(2*MIN_FILL, BLOCK);
    delay_ms=2;
    uint8_t data[BLOCK];
    assert(stream_buffer_start(receive));
    assert(stream_buffer_read(data,4)==4);
    assert(atomic_load(&position)>=MIN_FILL);
    verify(4);
    // Some data is available but the rest arrives after the prefill deadline.
    configure(4250,BLOCK);
    slow_at=BLOCK;
    delay_ms=1450;
    assert(stream_buffer_start(receive));
    int64_t begin=esp_timer_get_time();
    assert(stream_buffer_read(data,sizeof data)==BLOCK);
    // A staged next packet must not keep an already available first
    // packet behind a full second of prefill after a swipe.
    assert(esp_timer_get_time()-begin < 500000);
    stop();
    assert(atomic_load(&position)==4250);
    // A stalled source cannot block the read indefinitely; join before cleanup.
    configure(5000,BLOCK);
    delay_ms=2100;
    assert(stream_buffer_start(receive));
    begin=esp_timer_get_time();
    assert(stream_buffer_read(data,1)==-1);
    assert(esp_timer_get_time()-begin<2050000);
    stop();
}

static int read_local(void *output,size_t bytes)
{
    assert(bytes && bytes<=16*1024);
    if (step==16*1024) assert(bytes==step);
    return read_mock(output,bytes);
}

static void test_local_read_ahead(void)
{
    // Local playback must return the first header before a slow block that
    // would hold network prefill. The producer must still run during pause.
    configure(3*MIN_FILL,16*1024);
    slow_at=32*1024;
    delay_ms=40;
    uint8_t header[4];
    assert(stream_buffer_start_local(read_local));
    assert(!stream_buffer_start(receive));
    assert(stream_buffer_read(header,sizeof header)==4);
    size_t first=atomic_load(&position);
    assert(first>=32*1024 && first<MIN_FILL);
    for (unsigned i=0; i<1000 && atomic_load(&position)<=first; ++i) msleep(1);
    assert(atomic_load(&position)>first);
    stop();

    configure(1287133,16*1024);
    assert(stream_buffer_start_local(read_local));
    verify(0);
    configure(1287133,3507);
    assert(stream_buffer_start_local(read_local));
    verify(0);
    configure(512,57);
    assert(stream_buffer_start_local(read_local));
    verify(0);
    configure(2*MIN_FILL,BLOCK);
    fail_task=true;
    assert(!stream_buffer_start_local(read_local) && !atomic_load(&calls));
    fail_task=false;
    stop();
}

static void test_repeated_switch(void)
{
    for(int i=0;i<24;i++) {
        configure(1024*1024,BLOCK);
        assert(stream_buffer_start(receive));
        if (i % 2) {
            while (atomic_load(&position)<capacity) msleep(1);
        }
        stop();
    }
}

int main(void)
{
    test_start_rollback();
    test_eof_and_errors();
    test_prefill_and_pause();
    test_slow_source();
    test_local_read_ahead();
    test_repeated_switch();
    assert(atomic_load(&log_count)>0);
    puts("Prefetch, EOF, backpressure, timeouts and lifecycle passed");
}

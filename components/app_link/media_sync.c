// SPDX-License-Identifier: Apache-2.0
#include "media_sync.h"
#include "sync_guard.h"
#include "media_store.h"
#include "media_persist.h"
#include "app_link.h"
#include "link_internal.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "media_catalog.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"

enum {
    DIRECTORY_BYTES = 240 * 1024,
    CACHE_LIMIT = 16 * 1024 * 1024, RESERVE = 4 * 1024 * 1024,
    HEADROOM = 640 * 1024, // retain space for index swaps even when clip cache is full
    INDEX_MARGIN = 96 * 1024, // TLS, parser and allocation rounding
    STACK_BYTES = 16 * 1024, PRIORITY = 1, PERIOD_MS = 60000, OFFLINE_MS = 2000,
    MOUNT_POLL_MS = 200, WRITE_CHUNK = 4096,
    BATCH_LIMIT = 8, PCM_BYTES = 3200, PREFIX = 4 + PCM_BYTES, JPEG_MAX = 196608,
};
#define PSRAM (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

// Single sync writer. Under lock the player can pin exactly one immutable buffer.
// Slow HTTP, JSON parsing, frame checks and playback copies run outside the lock.
static struct {
    SemaphoreHandle_t lock;
    directory_t *directory;
    size_t bytes;
    struct {
        uint8_t *data;
        size_t size, pos;
        bool retired;
        bool stored;
        bool music;
    } player;
    atomic_bool ready, live;
    atomic_uint catalog_hash, availability;
    uint32_t clock;
    const uint8_t *saving; // Temporary pin held by the NAND writer.
    atomic_bool dirty;
    uint32_t rank[ENTRY_LIMIT];
    uint16_t order[ENTRY_LIMIT]; // Sync task only.
    bool disk; // Only the sync task decides whether to use the optional file store.
} cache;

static void lock(void) { (void)xSemaphoreTake(cache.lock, portMAX_DELAY); }
static void unlock(void) { (void)xSemaphoreGive(cache.lock); }

static size_t room(size_t margin)
{
    size_t free = heap_caps_get_free_size(PSRAM);
    return free > RESERVE + margin ? free - RESERVE - margin : 0;
}

static void *allocate(size_t size, size_t margin)
{
    if (!size || size > room(margin) || size > heap_caps_get_largest_free_block(PSRAM)) return NULL;
    return heap_caps_malloc(size, PSRAM);
}

static bool catalog_live(void)
{
    return atomic_load(&cache.live) && app_link_online();
}

bool media_has_choices(void)
{
    if (!atomic_load(&cache.ready)) return false;
    lock();
    bool available = cache.directory && cache.directory->choices.count > 1;
    unlock();
    return available;
}

void media_clear_choices(void)
{
    if (!atomic_load(&cache.ready)) return;
    lock();
    if (cache.directory) cache.directory->choices.count = 0;
    unlock();
}

int media_followup(const char *spoken, unsigned *clip)
{
    if (!clip) return 0;
    *clip = 0;
    if (!spoken || strlen(spoken) > TEXT_LIMIT || !atomic_load(&cache.ready)) return 0;
    char cleaned[TEXT_LIMIT + 1];
    catalog_normalize(cleaned, spoken);
    int pick = catalog_selection(catalog_term(cleaned));
    if (!pick) return 0;
    lock();
    directory_t *dir = cache.directory;
    int result = dir && dir->choices.count ? catalog_choose(dir, pick, clip, catalog_live()) : 0;
    unlock();
    return result;
}

int media_select(int kind, const char *query, unsigned *clip)
{
    if (!clip) return MISSING;
    *clip = 0;
    if (kind < 2 || kind > 4 || !query || strlen(query) > TEXT_LIMIT || !atomic_load(&cache.ready)) {
        return MISSING;
    }
    // One 401-byte scratch string on the 16 KiB recognition stack.
    char cleaned[TEXT_LIMIT + 1];
    catalog_normalize(cleaned, query);
    char *q = catalog_term(cleaned);
    if (*query && !*q) return MISSING;
    lock();
    int result = cache.directory ? catalog_resolve(cache.directory, kind, q, clip, catalog_live()) : MISSING;
    unlock();
    return result;
}

// The snapshot is immutable while this runs on the sync task. Gesture
// handlers need only the published generation, never a walk over PSRAM.
static uint32_t gallery_hash(const directory_t *dir)
{
    uint32_t version=UINT32_C(2166136261);
    for (size_t i=0;i<dir->count;i++) {
        const entry_t *e=&dir->entries[i];
        version=(version^e->kind)*UINT32_C(16777619);
        version=(version^e->id)*UINT32_C(16777619);
        version=(version^e->size)*UINT32_C(16777619);
        for (size_t j=0;j<ASSET_LEN;j++)
            version=(version^(uint8_t)e->asset[j])*UINT32_C(16777619);
    }
    return version;
}

unsigned app_link_gallery_revision(void)
{
    if (!atomic_load(&cache.ready)) return 0;
    unsigned online=app_link_online();
    unsigned live=online && atomic_load(&cache.live);
    unsigned version=atomic_load(&cache.catalog_hash) ^ online ^ (live<<1);
    if (!live) version^=atomic_load(&cache.availability)*UINT32_C(16777619);
    return version ? version : 1;
}

unsigned app_link_movies(unsigned *ids, unsigned capacity)
{
    return app_link_items(APP_VIDEO,ids,capacity);
}

unsigned app_link_items(unsigned kind, unsigned *ids, unsigned capacity)
{
    if (!ids || !capacity || !atomic_load(&cache.ready)) return 0;
    unsigned count = 0;
    lock();
    const directory_t *dir = cache.directory;
    bool live = catalog_live();
    for (size_t i = 0; dir && i < dir->count && count < capacity; ++i) {
        const entry_t *e = &dir->entries[i];
        if (playable(e, kind, live)) ids[count++] = e->id;
    }
    unlock();
    return count;
}

unsigned app_link_movie(unsigned current,int delta)
{
    return app_link_item(APP_VIDEO,current,delta);
}

unsigned app_link_item(unsigned kind,unsigned current,int delta)
{
    if (!atomic_load(&cache.ready)) return 0;
    unsigned first=0,last=0,before=0,after=0;
    lock();
    bool live = catalog_live();
    const directory_t *dir=cache.directory;
    for (size_t i=0;dir && i<dir->count;i++) {
        const entry_t *e=&dir->entries[i];
        if (!playable(e, kind, live)) continue;
        if (!first) first=e->id;
        if (e->id==current) before=last;
        if (current && last==current) after=e->id;
        last=e->id;
    }
    unlock();
    if (delta<0) return before ? before : last;
    return delta>0 && after ? after : first;
}

unsigned media_audio_label(unsigned clip,char *name,size_t cap,char asset[33])
{
    if (!atomic_load(&cache.ready) || !name || !cap || !asset) return 0;
    if (xSemaphoreTake(cache.lock,0)!=pdTRUE) return 0;
    const entry_t *e=catalog_find(cache.directory,clip);
    unsigned kind=e && (e->kind==APP_VOICE || e->kind==APP_MUSIC) ? e->kind : 0;
    if (kind) {
        size_t n=strlen(e->title);
        if (n>=cap) {
            n=cap-1;
            while (n && (e->title[n]&0xc0)==0x80) --n;
        }
        memcpy(name,e->title,n);
        name[n]=0;
        memcpy(asset,e->asset,ASSET_LEN+1);
    }
    unlock();
    return kind;
}

bool app_link_music_asset(unsigned clip,char asset[33])
{
    if (!clip || !asset || !atomic_load(&cache.ready)) return false;
    lock();
    const entry_t *e=catalog_find(cache.directory,clip);
    bool found=e && e->kind==APP_MUSIC;
    if (found) memcpy(asset,e->asset,ASSET_LEN+1);
    unlock();
    return found;
}

unsigned media_audio_tile(unsigned clip)
{
    if (!atomic_load(&cache.ready)) return false;
    lock();
    const entry_t *e=catalog_find(cache.directory,clip);
    unsigned audio=e && (e->kind==APP_MUSIC || e->kind==APP_VOICE) ? e->kind : 0;
    unlock();
    return audio;
}

bool media_thumb_source(unsigned clip, char *asset, size_t cap, void *dst,
                        size_t *bytes, bool *stored)
{
    if (!clip || !asset || cap < ASSET_LEN + 1 || !bytes || !stored || (!dst && *bytes) ||
        !atomic_load(&cache.ready)) return false;
    lock();
    const entry_t *e = catalog_find(cache.directory, clip);
    bool found = e && playable(e,e->kind,catalog_live());
    if (found) {
        memcpy(asset, e->asset, sizeof e->asset);
        *stored = e->stored;
        size_t n = *bytes < e->size ? *bytes : e->size;
        *bytes = e->data ? n : 0;
        if (*bytes) memcpy(dst, e->data, *bytes);
    }
    unlock();
    return found;
}

bool media_prefer_stream(unsigned clip)
{
    if (!atomic_load(&cache.ready) || !app_link_online()) return false;
    lock();
    const entry_t *e = catalog_find(cache.directory, clip);
    bool prefer = atomic_load(&cache.live) && e && e->kind == 2 && e->stored && !e->data;
    unlock();
    return prefer;
}

bool media_cached_open(unsigned clip)
{
    if (!atomic_load(&cache.ready)) return false;
    lock();
    entry_t *e = catalog_find(cache.directory, clip);
    bool idle=!cache.player.data && !cache.player.stored;
    bool ok = e && e->data && idle;
    char asset[ASSET_LEN+1];
    size_t size=0;
    if (idle && e && (e->data || e->stored)) e->played=++cache.clock;
    if (e && idle && e->stored) {
        memcpy(asset,e->asset,sizeof asset);
        size=e->size;
    }
    if (ok) {
        cache.player.data = e->data;
        cache.player.size = e->size;
        cache.player.pos = 0;
        cache.player.music = e->kind == APP_MUSIC;
    }
    unlock();
    if (ok) ESP_LOGI("xiaote_sync", "Playing from PSRAM");
    if (!ok && size && media_store_open(asset,size)) {
        cache.player.stored=true;
        ESP_LOGI("xiaote_sync","Playing from NAND");
        return true;
    }
    return ok;
}

bool media_cached_needs_prefetch(void)
{
    return cache.player.stored;
}

// Packet sizes vary with both the image and the 50/100 ms PCM flag.
static size_t packet_size(const uint8_t *data, size_t size, size_t *prefix)
{
    if (size < 4) return 0;
    uint32_t word = data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16 |
                    (uint32_t)data[3] << 24;
    *prefix = (word >> 31) ? 4 + PCM_BYTES / 2 : PREFIX;
    size_t jpeg = word & UINT32_C(0x7fffffff);
    if (size < *prefix || jpeg < 4 || jpeg > JPEG_MAX || jpeg > size - *prefix) return 0;
    return *prefix + jpeg;
}

unsigned media_cached_seek_music(unsigned start_ms)
{
    // PSRAM packets have been validated and are pinned through close. Walk
    // just the headers without holding the catalog lock or reading NAND.
    if (!cache.player.data || !cache.player.music || cache.player.pos) return 0;
    unsigned elapsed = 0;
    size_t pos = 0;
    while (start_ms - elapsed >= 50) {
        size_t prefix, remaining = cache.player.size - pos;
        size_t bytes = packet_size(cache.player.data + pos, remaining, &prefix);
        if (!bytes) return 0;
        unsigned duration = prefix == PREFIX ? 100 : 50;
        if (duration > start_ms - elapsed || bytes == remaining) break;
        pos += bytes;
        elapsed += duration;
    }
    cache.player.pos = pos;
    return elapsed;
}

int media_cached_read(void *dst, size_t bytes)
{
    if (!dst || !bytes) return -1;
    if (cache.player.stored) return media_store_read(dst,bytes);
    if (!cache.player.data) return -1;
    size_t left = cache.player.size - cache.player.pos;
    if (bytes > left) bytes = left;
    memcpy(dst, cache.player.data + cache.player.pos, bytes);
    cache.player.pos += bytes;
    return (int)bytes;
}

static void release(uint8_t *data, size_t size)
{
    cache.bytes -= size;
    heap_caps_free(data);
}

void media_cached_close(void)
{
    if (!atomic_load(&cache.ready)) return;
    if (cache.player.stored) {
        cache.player.stored=false;
        media_store_close();
        return;
    }
    lock();
    if (cache.player.retired) release(cache.player.data, cache.player.size);
    cache.player.data = NULL;
    cache.player.retired = false;
    unlock();
}

// The directory may already be serving online requests. Do all file I/O
// before taking the short publication lock and only change the availability bit.
static void attach_disk(directory_t *dir, const char *snapshot)
{
    if (snapshot && !media_store_save(snapshot, strlen(snapshot)))
        ESP_LOGW("xiaote_sync", "Failed to commit directory");
    for (size_t i=0; i<dir->count; ++i) {
        entry_t *e=&dir->entries[i];
        bool stored=e->size && media_store_has(e->asset,e->size);
        lock();
        if (e->stored!=stored && !e->data) atomic_fetch_add(&cache.availability,1);
        e->stored=stored;
        unlock();
    }
}

static directory_t *load_index(bool restore, char **pending)
{
    char *json = allocate(DIRECTORY_BYTES + 1, INDEX_MARGIN);
    if (!json) return NULL;
    int n = restore ? media_store_load(json,DIRECTORY_BYTES) : link_download("/sync", json, DIRECTORY_BYTES);
    directory_t *dir = NULL;
    if (n > 0 && n <= DIRECTORY_BYTES && !memchr(json, 0, (size_t)n)) {
        json[n] = 0;
        dir = allocate(sizeof(*dir), INDEX_MARGIN);
        if (dir && !catalog_parse(dir, json)) {
            heap_caps_free(dir);
            dir = NULL;
        }
        if (dir && pending) {
            *pending=json;
            return dir;
        }
        if (dir && cache.disk && !link_playing()) attach_disk(dir,restore ? NULL : json);
    }
    heap_caps_free(json);
    return dir;
}

static void publish(directory_t *dir, bool live)
{
    uint32_t version=gallery_hash(dir);
    lock();
    directory_t *old = cache.directory;
    dir->choices.count = 0;
    if (old && old->choices.count) {
        dir->choices = old->choices;
        for (size_t i = 0; i < dir->choices.count; ++i) {
            unsigned slot = old->choices.slots[i];
            if (!slot) continue;
            const entry_t *prior = &old->entries[slot - 1];
            const entry_t *now = catalog_find(dir, prior->id);
            bool same = now && prior->kind == now->kind && !strcmp(prior->asset, now->asset);
            dir->choices.slots[i] = same ? (uint16_t)(now - dir->entries + 1) : 0;
        }
    }
    for (size_t i = 0; old && i < old->count; ++i) {
        const entry_t *e = &old->entries[i];
        entry_t *fresh = catalog_find(dir, e->id);
        if (fresh && fresh->kind == e->kind && fresh->size == e->size &&
            !strcmp(fresh->asset, e->asset)) {
            fresh->data = e->data;
            fresh->played = e->played;
            fresh->pending = e->pending;
        } else if (!e->data) {
            continue;
        } else if (cache.player.data == e->data) {
            cache.player.retired = true;
        } else {
            release(e->data, e->size);
        }
    }
    cache.directory = dir;
    atomic_store(&cache.catalog_hash,version);
    atomic_store(&cache.live, live);
    unlock();
    heap_caps_free(old);
}

static bool packets_ok(const uint8_t *data, size_t size)
{
    while (size) {
        size_t prefix;
        size_t bytes = packet_size(data, size, &prefix);
        if (!bytes) return false;
        size_t n = bytes - prefix;
        const uint8_t *jpeg = data + prefix;
        if (jpeg[0] != 255 || jpeg[1] != 216 || jpeg[n - 2] != 255 || jpeg[n - 1] != 217) {
            return false;
        }
        data += bytes;
        size -= bytes;
    }
    return true;
}

// One media-worker staging buffer. It is never borrowed by the renderer or
// filesystem writer. Recheck the ID, asset and length on publication.
static struct {
    unsigned id;
    size_t size, used;
    char asset[ASSET_LEN+1];
    uint8_t *data;
    bool invalid;
} capture;

// Called under the catalog lock. Evict the oldest unpinned duplicate first.
// A RAM-only item awaiting a disk write is left with the writer until idle.
static void make_room(size_t bytes,bool validated)
{
    directory_t *dir=cache.directory;
    while (bytes>CACHE_LIMIT-cache.bytes || (!validated && bytes>room(HEADROOM))) {
        entry_t *victim=NULL;
        for (size_t i=0;i<dir->count;i++) {
            entry_t *e=&dir->entries[i];
            if ((!validated && !e->stored) || !e->data || e->data==cache.saving || e->data==cache.player.data) continue;
            if (!victim || (e->stored && !victim->stored) ||
                (e->stored==victim->stored && e->played<victim->played)) victim=e;
        }
        if (!victim) break;
        release(victim->data,victim->size);
        victim->data=NULL;
        if (!victim->stored) atomic_fetch_add(&cache.availability,1);
        victim->pending=!victim->stored;
    }
}

// A full-screen still can be opened by the preview worker during music.
// Mark it for the normal verified cache pass without touching live audio.
void media_photo_seen(unsigned clip,const char *asset,const void *data,size_t bytes)
{
    if (!atomic_load(&cache.ready) || !asset || !data || !bytes || !packets_ok(data,bytes)) return;
    lock();
    entry_t *e=catalog_find(cache.directory,clip);
    if (e && e->kind==APP_IMAGE && e->size==bytes && !strcmp(e->asset,asset)) {
        e->played=++cache.clock;
        if (!e->stored && !e->data) {
            e->pending=true;
            atomic_store(&cache.dirty,true);
        }
    }
    unlock();
}

void media_capture_begin(unsigned clip,const char *asset,size_t bytes)
{
    if (!clip || !asset || !bytes || !atomic_load(&cache.ready)) return;
    lock();
    entry_t *e=catalog_find(cache.directory,clip);
    if (e && !e->data && e->size==bytes && (!*asset || !strcmp(e->asset,asset))) {
        capture.id=clip;
        capture.size=bytes;
        memcpy(capture.asset,e->asset,sizeof capture.asset);
        if (*asset && bytes<=CACHE_LIMIT) {
            make_room(bytes,false);
            // The temporary allocation is also bounded by the free-space reserve.
            // Never evict the only copy before the replacement is validated.
            capture.data=allocate(bytes,HEADROOM);
        }
    }
    unlock();
}

void media_capture_write(const void *src,size_t bytes)
{
    if (!capture.id || capture.invalid) return;
    if (!src || bytes>capture.size-capture.used) {
        capture.invalid=true;
        return;
    }
    if (capture.data) memcpy(capture.data+capture.used,src,bytes);
    capture.used+=bytes;
}

void media_capture_end(bool eof)
{
    if (!capture.id) return;
    bool complete=eof && !capture.invalid && capture.used==capture.size;
    bool valid=complete && (!capture.data || packets_ok(capture.data,capture.size));
    if (valid) {
        lock();
        entry_t *e=catalog_find(cache.directory,capture.id);
        if (e && e->size==capture.size && !strcmp(e->asset,capture.asset)) {
            if (capture.data && !e->data) make_room(e->size,true);
            if (capture.data && !e->data && e->size<=CACHE_LIMIT-cache.bytes) {
                if (!e->stored) atomic_fetch_add(&cache.availability,1);
                e->data=capture.data;
                capture.data=NULL;
                cache.bytes+=e->size;
            }
            e->played=++cache.clock;
            e->pending=!e->data && !e->stored;
            if (!e->stored) atomic_store(&cache.dirty,true);
        }
        unlock();
    }
    heap_caps_free(capture.data);
    memset(&capture,0,sizeof capture);
}

// Reuse a validated PSRAM package without another network transfer.
static bool persist_cached(const entry_t *e, const uint8_t *data)
{
    if (!media_store_begin(e->asset, e->size)) return false;
    size_t pos = 0;
    while (pos < e->size && !link_playing()) {
        size_t n = e->size - pos;
        if (n > WRITE_CHUNK) n = WRITE_CHUNK;
        if (!media_store_write(data + pos, n)) break;
        pos += n;
    }
    bool complete = pos == e->size && !link_playing();
    return media_store_finish(complete) && complete;
}

static bool keep_file(const char *asset,size_t bytes,void *ctx)
{
    directory_t *dir=ctx;
    for (size_t i=0;i<dir->count;i++) {
        entry_t *e=&dir->entries[i];
        if (e->wanted && e->size==bytes && !strcmp(e->asset,asset)) return true;
    }
    return false;
}

// Only a successful playback or an existing local copy qualifies. A cold
// catalog fetch must not download an entire library in popularity order.
static size_t plan_files(directory_t *dir,size_t budget)
{
    size_t count=0;
    lock();
    for (size_t i=0;i<dir->count;i++) {
        entry_t *e=&dir->entries[i];
        e->wanted=false;
        if (!e->size || (!e->stored && !e->data && !e->pending)) continue;
        cache.rank[i]=e->played;
        cache.order[count++]=(uint16_t)i;
    }
    unlock();
    // The sync task owns this immutable snapshot of recency. Never sort
    // while the renderer might be waiting for the catalog lock.
    for (size_t i=1;i<count;i++) {
        size_t at=i;
        uint16_t slot=cache.order[i];
        while (at && cache.rank[cache.order[at-1]]<cache.rank[slot]) {
            cache.order[at]=cache.order[at-1];
            at--;
        }
        cache.order[at]=slot;
    }
    for (size_t i=0;i<count;i++) {
        entry_t *e=&dir->entries[cache.order[i]];
        if (e->size<=budget) {
            e->wanted=true;
            budget-=e->size;
        }
    }
    return count;
}

static void save_one(entry_t *e)
{
    lock();
    cache.saving=e->data;
    unlock();
    bool saved=false;
    if (cache.saving) {
        saved=persist_cached(e,cache.saving);
    } else if (catalog_live()) {
        char path[64];
        int n=snprintf(path,sizeof path,"/sync/%u/%s",e->id,e->asset);
        if (n>0 && n<(int)sizeof path) saved=media_persist(path,e->asset,e->size);
    }
    lock();
    cache.saving=NULL;
    if (saved) {
        if (!e->data) atomic_fetch_add(&cache.availability,1);
        e->stored=true;
        e->pending=false;
    }
    if (!saved && link_playing()) atomic_store(&cache.dirty,true);
    unlock();
}

static void fill_cache(directory_t *dir)
{
    if (!dir || link_playing()) return;
    atomic_store(&cache.dirty,false);
    if (!cache.disk) return;
    size_t budget=media_store_budget();
    if (!budget || link_playing()) return;
    size_t count=plan_files(dir,budget);
    media_store_prune(keep_file,dir);
    unsigned attempts=0;
    for (size_t i=0;i<count;i++) {
        entry_t *e=&dir->entries[cache.order[i]];
        if (!e->wanted) {
            if (e->stored && !media_store_has(e->asset,e->size)) {
                lock();
                if (!e->data) atomic_fetch_add(&cache.availability,1);
                e->stored=false;
                unlock();
            }
            continue;
        }
        if (e->stored) continue;
        if (link_playing() || attempts>=BATCH_LIMIT) {
            atomic_store(&cache.dirty,true);
            continue;
        }
        ++attempts;
        save_one(e);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static directory_t *refresh(char **pending)
{
    directory_t *dir = load_index(false,pending);
    if (link_playing()) {
        heap_caps_free(dir);
        return NULL;
    }
    if (!dir) {
        atomic_store(&cache.live, false);
        ESP_LOGW("xiaote_sync", "Directory unavailable, keeping previous cache");
        return NULL;
    }
    publish(dir, true);
    ESP_LOGI("xiaote_sync", "Directory ready, %u items", (unsigned)dir->count);
    return dir;
}

enum { MOUNT_PENDING, MOUNT_READY, MOUNT_FAILED };

static void mount_task(void *arg)
{
    atomic_int *state=arg;
    atomic_store(state,media_store_start() ? MOUNT_READY : MOUNT_FAILED);
    vTaskSuspend(NULL); // The sync owner joins and releases this WithCaps task.
}

static bool can_sync(void)
{
    return app_link_online() && link_key_hex()[0] && !link_playing();
}

// A full NAND space check can take tens of seconds. Publish a validated
// online catalog once Wi-Fi is ready while the helper finishes mounting.
// The player can start as soon as the first snapshot is published.
static bool start_cache(void)
{
    atomic_int state=MOUNT_PENDING;
    TaskHandle_t helper=NULL;
    directory_t *early=NULL;
    char *pending=NULL;
    if (room(INDEX_MARGIN)>=STACK_BYTES &&
        xTaskCreateWithCaps(mount_task,"media_mount",STACK_BYTES,&state,PRIORITY,
                            &helper,PSRAM)==pdPASS) {
        bool attempted=false;
        while (atomic_load(&state)==MOUNT_PENDING) {
            if (!attempted && can_sync()) {
                attempted=true;
                early=refresh(&pending);
            }
            vTaskDelay(pdMS_TO_TICKS(MOUNT_POLL_MS));
        }
        vTaskDeleteWithCaps(helper);
        cache.disk=atomic_load(&state)==MOUNT_READY;
    } else {
        cache.disk=media_store_start();
    }
    // A playback request can also interrupt the initial online fetch. Defer
    // local recovery until its files can be checked, even if Wi-Fi drops.
    while (cache.disk && link_playing()) vTaskDelay(pdMS_TO_TICKS(OFFLINE_MS));
    if (cache.disk && early) {
        attach_disk(early,pending);
    } else if (cache.disk) {
        directory_t *restored=load_index(true,NULL);
        if (restored) {
            publish(restored, false);
            ESP_LOGI("xiaote_sync","Restored cached directory");
        }
    }
    heap_caps_free(pending);
    audio_card_sync(cache.disk);
    if (early && can_sync()) fill_cache(early);
    return early!=NULL;
}

static void sync_task(void *arg)
{
    (void)arg;
    while (link_playing() || !sync_worker_begin()) vTaskDelay(pdMS_TO_TICKS(OFFLINE_MS));
    bool fresh=start_cache();
    for (;;) {
        bool available=can_sync();
        if (!fresh && available) fill_cache(refresh(NULL));
        sync_worker_end(cache.disk);
        fresh=false;
        unsigned period = available ? PERIOD_MS : OFFLINE_MS;
        for (unsigned elapsed = 0; elapsed < period; elapsed += OFFLINE_MS) {
            vTaskDelay(pdMS_TO_TICKS(OFFLINE_MS));
            if (!sync_worker_begin()) continue;
            if (!link_playing()) {
                audio_card_sync(cache.disk);
                recording_sync_step(cache.disk);
                learning_sync_step(cache.disk);
            }
            if (!link_playing() && atomic_load(&cache.dirty) && cache.directory)
                fill_cache(cache.directory);
            sync_worker_end(cache.disk);
        }
        while (!sync_worker_begin()) vTaskDelay(pdMS_TO_TICKS(OFFLINE_MS));
    }
}

void media_sync_start(void)
{
    // Sole startup caller is the Wi-Fi owner. Readers use ready for publication.
    if (atomic_load(&cache.ready)) return;
    if (room(INDEX_MARGIN) < STACK_BYTES || !(cache.lock = xSemaphoreCreateMutex())) return;
    if (xTaskCreateWithCaps(sync_task, "media_sync", STACK_BYTES, NULL, PRIORITY,
                            NULL, PSRAM) != pdPASS) {
        vSemaphoreDelete(cache.lock);
        cache.lock = NULL;
        ESP_LOGW("xiaote_sync", "Cannot start cache worker");
        return;
    }
    atomic_store(&cache.ready, true);
}

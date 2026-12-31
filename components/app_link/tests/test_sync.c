// SPDX-License-Identifier: Apache-2.0
#include "test_sync.h"
#include "app_link.h"
#include "media_store.h"
#include "media_sync.h"
#include "media_catalog.h"
#include "link_internal.h"

#define MIB (1024 * 1024)
#define ASSET "0123456789abcdef0123456789abcdef"
#define MOVIE "{\"id\":21,\"kind\":2,\"name\":\"磁悬浮列车\",\"tags\":\"高铁 红色\",\"bytes\":3209,\"asset\":\"" ASSET "\"}"
#define OTHER "{\"id\":22,\"kind\":2,\"name\":\"小火车\",\"tags\":\"高铁 蓝色\",\"bytes\":3209,\"asset\":\"" ASSET "\"}"
#define AUDIO "{\"id\":23,\"kind\":3,\"name\":\"ABC Song\",\"tags\":\"音乐\",\"bytes\":3209,\"asset\":\"" ASSET "\"}"
#define VOICE "{\"id\":24,\"kind\":4,\"name\":\"水声\",\"tags\":\"马桶冲水\",\"bytes\":3209,\"asset\":\"" ASSET "\"}"
#define LARGE "{\"id\":25,\"kind\":2,\"name\":\"超长电影\",\"tags\":\"\",\"bytes\":4294967297,\"asset\":\"" ASSET "\"}"
#define FULL "[" MOVIE "," OTHER "," AUDIO "," VOICE "," LARGE "]"
#define PICK(id, kind, name) "{\"id\":" #id ",\"kind\":" #kind ",\"name\":\"" name "\",\"tags\":\"\",\"bytes\":4294967297,\"asset\":\"" ASSET "\"}"
#define BLUE_A PICK(24, 2, "蓝妹妹")
#define BLUE_B PICK(19, 2, "蓝妹妹")
#define BLUE_FEATURE PICK(42, 2, "蓝妹妹旅行记")
#define BLUES "[" BLUE_FEATURE "," BLUE_A "," BLUE_B "]"

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static void (*runner)(void *);
static jmp_buf back;
static bool online = true, ready = true, fail_timer, fail_mutex;
static size_t free_bytes = 24*MIB, largest = 24*MIB, held_bytes;
static int alloc_failure, created, calls, files, response, special;
static const char *list = FULL;
static bool check_unpublished;
static unsigned directory_ready;

void mock_sync_info(const char *tag, const char *message, ...)
{
    if (!strcmp(tag, "xiaote_sync") && strstr(message, "Directory ready")) ++directory_ready;
}
static bool valid_large;
static const char *train_route, *train_file;

static const char *boot;
static bool streaming;
static void (*mount_fn)(void *);
static void *mount_arg;
static int wait_ticks, joined;
static void boot_tick(void);
static bool retry_warm;
static void retry_tick(unsigned ms);

int xTaskCreateWithCaps(void (*fn)(void *), const char *name, int stack, void *arg,
                        unsigned priority, void *out, unsigned caps)
{
    assert(name && stack >= 14000 && priority <= 2 && (caps & MALLOC_CAP_SPIRAM));
    if (out) {
        assert(arg && !mount_fn);
        if (!boot || !strcmp(boot,"fallback")) return 0;
        mount_arg=arg;
        mount_fn=fn;
        *(TaskHandle_t *)out=arg;
        return pdPASS;
    }
    assert(!arg);
    if (fail_timer) return 0;
    runner = fn;
    ++created;
    return pdPASS;
}
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return fail_mutex ? NULL : &mutex; }
void vTaskSuspend(TaskHandle_t task) { assert(!task && mount_fn); }
void vTaskDeleteWithCaps(TaskHandle_t task)
{
    assert(task==mount_arg && mount_fn);
    mount_fn=NULL;
    ++joined;
}
void vTaskDelay(unsigned ms)
{
    if (retry_warm && ms >= 1000) retry_tick(ms);
    else if (mount_fn) boot_tick();
    else if (boot && streaming && ms >= 1000) {
        assert(joined == 1 && !media_cached_open(21));
        streaming = false;
    } else if (ms >= 1000) longjmp(back, (int)ms);
}
size_t heap_caps_get_free_size(unsigned caps) { assert(caps & MALLOC_CAP_SPIRAM); return free_bytes; }
size_t heap_caps_get_largest_free_block(unsigned caps)
{ assert(caps & MALLOC_CAP_SPIRAM); return largest < free_bytes ? largest : free_bytes; }
void *heap_caps_malloc(size_t bytes, unsigned caps)
{
    assert((caps & MALLOC_CAP_SPIRAM) && bytes && bytes <= largest && free_bytes >= bytes + 4*MIB);
    if (alloc_failure && --alloc_failure == 0) return NULL;
    size_t *ptr = malloc(sizeof(size_t) + bytes);
    assert(ptr);
    *ptr = bytes;
    free_bytes -= bytes;
    held_bytes += bytes;
    return ptr + 1;
}
void heap_caps_free(void *ptr)
{
    if (!ptr) return;
    size_t *base = (size_t *)ptr - 1;
    free_bytes += *base;
    held_bytes -= *base;
    free(base);
}
bool app_link_online(void) { return online; }
const char *link_key_hex(void) { return ready ? "fake" : ""; }

int link_download(const char *path, void *dst, size_t capacity)
{
    assert(online);
    assert(!pthread_mutex_trylock(&mutex));
    pthread_mutex_unlock(&mutex);
    if (!strcmp(path, "/sync")) {
        assert(!app_link_begin_shutdown());
        calls++;
        if (boot && !strcmp(boot, "interrupted")) {
            streaming = true;
            return -1;
        }
        if (!list) return -1;
        size_t len = strlen(list);
        if (len > capacity) return (int)len;
        memcpy(dst, list, len);
        return (int)len;
    }
    if (train_route) {
        assert(!strcmp(path, train_route));
        FILE *src = fopen(train_file, "rb");
        assert(src && capacity && capacity <= 16u*MIB);
        size_t n = fread(dst, 1, capacity, src);
        assert(n == capacity && fgetc(src) == EOF && !ferror(src) && fclose(src) == 0);
        ++files;
        return (int)n;
    }
    char expected[64];
    unsigned id = 0;
    assert(sscanf(path, "/sync/%u/", &id) == 1);
    snprintf(expected, sizeof(expected), "/sync/%u/" ASSET, id);
    assert(!strcmp(path, expected) && id >= 21 && id <= 24);
    if (valid_large) {
        assert(!(capacity % 3209));
        for (size_t at = 0; at < capacity; at += 3209) {
            uint8_t *packet = (uint8_t *)dst + at;
            memcpy(packet, "\x05\0\0\0", 4);
            memcpy(packet+3204, "\xff\xd8z\xff\xd9", 5);
        }
        ++files;
        return (int)capacity;
    }
    assert(capacity == 3209);
    ++files;
    if (check_unpublished) assert(!media_cached_open(id));
    uint8_t *data = dst;
    memset(data, (int)id, capacity);
    memcpy(data, "\x05\0\0\0", 4);
    memcpy(data+3204, "\xff\xd8z\xff\xd9", 5);
    if (id == (unsigned)special) {
        if (response == 1) return -1;
        if (response == 2) return 3208;
        if (response == 3) data[3208] = 0;
        if (response == 4) data[0] = 129;
        if (response == 5) { streaming = true; return 3208; }
        if (response == 6) streaming = true;
    }
    return (int)capacity;
}

static void cycle(const char *json)
{
    list = json;
    int delay = setjmp(back);
    if (!delay) runner(NULL);
    assert(delay >= 1000 && delay <= 61000);
}

static void expect(int kind, const char *term, int answer, unsigned id)
{
    unsigned clip = 19;
    assert(media_select(kind,term,&clip) == answer && clip == id);
}

static void follow(const char *spoken, int result, unsigned id)
{
    unsigned clip = 777;
    assert(media_followup(spoken, &clip) == result && clip == id);
}

static void read_one(unsigned id)
{
    uint8_t packet[3500];
    assert(media_cached_open(id) && !media_cached_open(id));
    assert(media_cached_needs_prefetch() == (getenv("COLD_START") != NULL));
    assert(media_cached_read(NULL,1) == -1 && media_cached_read(packet,0) == -1);
    assert(media_cached_read(packet,5) == 5 && packet[4] == id);
    assert(media_cached_read(packet,sizeof(packet)) == 3204);
    assert(media_cached_read(packet,1) == 0);
    media_cached_close();
    media_cached_close();
    assert(!media_cached_needs_prefetch());
    assert(media_cached_read(packet,1) == -1);
}

#include "storage_fixture.h"
#include "test_demand.h"

// The mock scheduler withholds NAND until the early index can be used.
static void boot_tick(void)
{
    assert(boot && ++wait_ticks<=4);
    if (wait_ticks==1) {
        assert(!calls);
        online=true;
        return;
    }
    assert(calls==1 && !fetches);
    if (!strcmp(boot,"invalid") || !strcmp(boot,"interrupted")) {
        assert(!directory_ready);
        online=false;
    } else {
        assert(directory_ready==1);
        assert(app_link_movie(0,0)==(!strcmp(boot,"withdrawn") ? 0 : 22));
        if (strcmp(boot,"withdrawn")) {
            assert(!files && !media_cached_open(22));
            played(22);
            assert(media_cached_open(22));
            assert(!media_cached_needs_prefetch());
            media_cached_close();
        }
        if (!strcmp(boot,"lost")) online=false;
        if (!strcmp(boot,"playing")) streaming=true;
    }
    mount_fn(mount_arg);
}

static void startup_test(void)
{
    mounted=strcmp(boot,"failed")!=0;
    saved=has_data=true;
    online=false;
    media_sync_start();
    if (!strcmp(boot,"fallback")) {
        cycle(NULL);
        assert(app_link_movie(0,0)==21 && !joined && !calls);
        return;
    }
    bool withdrawn=!strcmp(boot,"withdrawn");
    bool invalid=!strcmp(boot,"invalid") || !strcmp(boot,"interrupted");
    cycle(withdrawn?"[]":invalid?"[{}]":"[" OTHER "]");
    assert(joined==1 && calls==1 && !fetches);
    assert(app_link_movie(0,0)==(withdrawn ? 0 : invalid ? 21 : 22));
    assert(!files);
    assert(saved!=withdrawn);
    if (!withdrawn) {
        assert(media_cached_open(invalid?21:22));
        assert(media_cached_needs_prefetch()==invalid);
        media_cached_close();
    }
    puts("Early catalog, late NAND, revocation and recovery PASS");
}

// Simulate an uninterrupted minute of worker lifetime, without rebooting
// between scheduler ticks. No retry may fetch a second directory.
static void retry_tick(unsigned ms)
{
    static unsigned tick;
    assert(ms<=2000 && calls==1 && !fetches && !files);
    ++tick;
    if (tick==1) {
        assert(!has_data);
        streaming=true;
        played(21);
    } else if (tick==2) {
        assert(!has_data);
        streaming=false;
        interrupt_write=true;
    } else if (tick==3) {
        assert(!has_data && streaming);
        streaming=interrupt_write=false;
        read_one(21);
    } else {
        assert(has_data);
        read_one(21);
        longjmp(back,(int)ms);
    }
}

static void retry_test(void)
{
    mounted=true;
    retry_warm=true;
    media_sync_start();
    cycle("[" MOVIE "]");
    puts("Persistence deferred during playback, retry without network transfer PASS");
}

static void movie_snapshot_test(void)
{
    unsigned ids[4] = {0, 0, 0, 999};
    unsigned revision=app_link_gallery_revision();
    cycle(FULL);
    assert(revision && revision==app_link_gallery_revision());
    cycle("[" OTHER "," MOVIE "," AUDIO "," VOICE "," LARGE "]");
    assert(revision!=app_link_gallery_revision());
    char replacement[] = FULL;
    char *last=strstr(strstr(replacement, "超长电影"), ASSET);
    assert(last);
    last[0]='f';
    cycle(replacement);
    assert(revision!=app_link_gallery_revision());
    cycle(FULL);
    assert(revision==app_link_gallery_revision());
    assert(!app_link_movies(NULL, 4) && !app_link_movies(ids, 0));
    assert(app_link_movies(ids, 1) == 1 && ids[0] == 21 && !ids[1]);
    assert(app_link_movies(ids, 4) == 3 && ids[0] == 21 && ids[1] == 22 &&
           ids[2] == 25 && ids[3] == 999);
    online=false;
    assert(app_link_movies(ids, 4) == 2 && ids[0] == 21 && ids[1] == 22);
    assert(revision!=app_link_gallery_revision());
    online=true;
    assert(revision==app_link_gallery_revision());

    char asset[33];
    bool stored=true;
    uint8_t prefix[3210] = {0};
    size_t count=6;
    assert(!media_thumb_source(21, NULL, 33, prefix, &count, &stored));
    assert(!media_thumb_source(21, asset, 32, prefix, &count, &stored));
    assert(!media_thumb_source(21, asset, 33, prefix, NULL, &stored));
    assert(!media_thumb_source(21, asset, 33, prefix, &count, NULL));
    count=6;
    assert(!media_thumb_source(21, asset, 33, NULL, &count, &stored));
    assert(media_thumb_source(23, asset, 33, prefix, &count, &stored));
    assert(media_audio_tile(23) && !media_audio_tile(21));
    assert(!media_thumb_source(777, asset, 33, prefix, &count, &stored));
    count=0;
    assert(media_thumb_source(21, asset, 33, NULL, &count, &stored));
    assert(!strcmp(asset, ASSET) && !stored && !count);
    count=6;
    assert(media_cached_open(21));
    assert(media_thumb_source(22, asset, 33, prefix, &count, &stored));
    assert(!stored && count==6 && prefix[4]==22 && !prefix[6]);
    assert(media_cached_read(prefix, 5)==5 && prefix[4]==21);
    media_cached_close();
    count=sizeof prefix;
    assert(media_thumb_source(21, asset, 33, prefix, &count, &stored));
    assert(count==3209 && prefix[3208]==0xd9 && !prefix[3209]);
    assert(media_thumb_source(25, asset, 33, prefix, &count, &stored));
    assert(!count && !stored);
}

static void hot_cache_test(void)
{
    mounted=has_data=true;
    media_sync_start();
    cycle("[" MOVIE "]");
    assert(!fetches && !files && media_prefer_stream(21));
    online=false;
    assert(!media_prefer_stream(21) && media_cached_open(21));
    assert(media_cached_needs_prefetch());
    media_cached_close();
    online=true;
    played(21);
    assert(!media_prefer_stream(21));
    read_one(21);
    cycle("[]");
    assert(!has_data && !media_cached_open(21));
    cycle("[" AUDIO "]");
    played(23);
    saved=false; // fixture restore always returns MOVIE; exercise the running catalog instead
    cycle("[" AUDIO "]");
    assert(has_data && !fetches && !files);
    read_one(23);
    cycle("[]");
    cycle("[" VOICE "]");
    played(24);
    saved=false;
    interrupt_write=true;
    cycle("[" VOICE "]");
    assert(streaming && !has_data && !fetches);
    read_one(24);
    streaming=interrupt_write=false;
    saved=false;
    cycle("[" VOICE "]");
    assert(has_data && !files && !fetches);
    puts("Hot cache replays without download, NAND fallback and interrupted persistence PASS");
}

static void initial(void)
{
    media_clear_choices();
    assert(!media_has_choices());
    follow("第一个", 0, 0);
    expect(2,"",20,0);
    media_cached_close();
    assert(!media_cached_open(21));
    fail_mutex = true;
    media_sync_start();
    fail_mutex = false;
    fail_timer = true;
    media_sync_start();
    fail_timer = false;
    media_sync_start();
    media_sync_start();
    assert(runner && created == 1);
    online = false;
    cycle(FULL);
    online = true;
    ready = false;
    cycle(FULL);
    ready = true;
    assert(!calls);
    check_unpublished = true;
    cycle(FULL);
    check_unpublished = false;
    assert(calls == 1 && files == 0); // metadata only on a clean start
    played(21); played(22); played(23); played(24);
    cycle(FULL);
    assert(calls == 2 && !files);
}

static void search(void)
{
    expect(2,"磁悬浮",2,21);
    expect(2,"我想看磁悬浮列车",2,21);
    expect(2,"红色",2,21);
    expect(2,"高铁",21,0);
    expect(2,"",2,21);
    expect(2,"超长电影",2,25);
    expect(2,"宇宙飞船",20,0);
    expect(3,"abc song",3,23);
    expect(4,"马桶冲水",4,24);
    expect(5,"水声",20,0);
    expect(4,"磁悬浮",20,0);
    expect(3,NULL,20,0);
    assert(media_select(2,"",NULL) == 20);
    assert(!media_cached_open(25));
    read_one(21);
    read_one(24);
}

static void offline_selection(void)
{
    const char *mixed = "[" PICK(28, 2, "磁悬浮列车") "," MOVIE ","
        PICK(29, 2, "磁悬浮旅行") "," LARGE "," PICK(30, 3, "ABC Song") "," AUDIO ","
        PICK(31, 4, "水声") "," VOICE "]";
    cycle(mixed);
    expect(2, "磁悬浮列车", 2, 28);
    assert(media_has_choices());
    online = false;
    follow("第一个", 20, 0); // old numbers must not shift to the surviving asset
    follow("第二个", 2, 21);
    expect(2, "磁悬浮列车第一个", 20, 0);
    expect(2, "磁悬浮列车", 2, 21); // start a fresh search with only playable titles
    assert(!media_has_choices());
    expect(2, "磁悬浮", 2, 21);
    expect(2, "超长电影", 20, 0);
    expect(3, "abc song", 3, 23);
    expect(4, "水声", 4, 24);

    online = true;
    cycle(mixed);
    expect(2, "超长电影", 2, 25);
    expect(2, "磁悬浮", 21, 0);
    cycle(NULL); // Wi-Fi still has an IP, but the last studio refresh failed
    follow("第一个", 20, 0);
    follow("第二个", 2, 21);
    follow("最后一个", 20, 0);
    cycle(mixed);
    follow("第一个", 2, 28);
    follow("最后一个", 2, 29);
    cycle(NULL);
    expect(2, "磁悬浮列车", 2, 21);
    expect(2, "磁悬浮", 2, 21);
    expect(2, "超长电影", 20, 0);
    expect(3, "abc song", 3, 23);
    expect(4, "水声", 4, 24);
    cycle(BLUES);
    cycle(NULL);
    expect(2, "", 20, 0);
    expect(2, "蓝妹妹", 20, 0);
    assert(!media_has_choices());
    cycle(FULL);
}

static void choices(void)
{
    cycle(BLUES);
    expect(2, "我想看蓝妹妹。", 2, 24);  // identical titles beat the longer partial match
    assert(media_has_choices());
    follow("第一个", 2, 24);
    follow("换一个！", 2, 19);
    follow("换一个", 2, 24);
    follow("我要看第二个。", 2, 19);
    follow("第3个", 20, 0);
    follow("暂停", 0, 0);
    expect(2, "蓝妹妹 第一个", 2, 24);
    expect(2, "蓝妹妹，第二个。", 2, 19);
    expect(2, "蓝妹妹 第三个", 20, 0);
    expect(2, "蓝妹妹", 2, 24);
    cycle("[" BLUE_B "," BLUE_FEATURE "," BLUE_A "]");
    follow("第二个", 2, 19); // popularity reordering cannot change the spoken numbers
    expect(2, "蓝妹妹 第一个", 2, 24);
    expect(2, "蓝妹妹换一个", 2, 19);
    cycle("[" BLUE_B "," BLUE_FEATURE "]");
    follow("第一个", 20, 0); // removed item must never redirect to what is now first
    expect(2, "蓝妹妹 第一个", 20, 0);
    expect(2, "蓝妹妹", 2, 19);
    assert(!media_has_choices());
    follow("第二个", 0, 0);

    cycle(FULL);
    expect(2, "高铁", 21, 0);
    assert(media_has_choices());
    follow("就，第一个吧！", 2, 21);
    follow("第1个", 2, 21);
    follow("1", 2, 21);
    follow("最后一个", 2, 22);
    follow("随便一个", 2, 21);
    follow("我要看第二个", 2, 22);
    follow("第0个", 20, 0);
    follow("第十二个", 20, 0);
    follow("第一百零二个", 20, 0);
    follow("第二百五十六个", 20, 0);
    follow("第99999999999999999999999个", 20, 0);
    follow("第二个是什么故事？", 0, 0);
    follow("今天星期一", 0, 0);
    expect(2, "高铁 第一个", 2, 21);
    expect(2, "第二个", 2, 22);
    media_clear_choices();
    assert(!media_has_choices());
    follow("第二个", 0, 0);
    expect(2, "第二个", 20, 0);
    cycle("[" PICK(34, 2, "小火车第一个") "," PICK(33, 2, "小火车") "]");
    expect(2, "小火车第一个", 2, 34); // actual full title wins over an apparent suffix
    cycle("[" PICK(77, 3, "儿歌一") "," PICK(78, 3, "儿歌二") ","
                PICK(79, 4, "故事一") "," PICK(80, 4, "故事二") "]");
    expect(3, "我想听儿歌", 21, 0);
    follow("听第二个", 3, 78);
    expect(4, "故事", 21, 0);
    follow("第1个。", 4, 79);
    expect(2, "火车", 20, 0);
    assert(!media_has_choices());
    cycle(FULL);
    played(21); played(22);
}

static void removal(void)
{
    unsigned char bytes[16];
    assert(media_cached_open(21));
    cycle("[" OTHER "]");
    expect(2,"磁悬浮",20,0);
    assert(media_cached_read(bytes,sizeof bytes) == sizeof bytes && bytes[4] == 21);
    size_t before = held_bytes;
    media_cached_close();
    assert(before - held_bytes >= 3209);
    assert(!media_cached_open(21));
    read_one(22);
    cycle("[]");
    expect(2,"",20,0);
    assert(!media_cached_open(22));
}

static void full_directory_choices(void)
{
    char json[256 * 160];
    size_t used = 0;
    for (unsigned i = 1; i <= 256; ++i) {
        int n = snprintf(json + used, sizeof(json) - used,
                         "%c{\"id\":%u,\"kind\":2,\"name\":\"小火车%u\","
                         "\"tags\":\"\",\"bytes\":4294967297,\"asset\":\"" ASSET "\"}",
                         i == 1 ? '[' : ',', i, i);
        assert(n > 0 && (size_t)n < sizeof(json) - used - 2);
        used += (size_t)n;
    }
    memcpy(json + used, "]", 2);
    cycle(json);
    expect(2, "小火车", 21, 0);
    follow("第十二个", 2, 12);
    follow("第一百零二个", 2, 102);
    follow("第二百五十六个", 2, 256);
    follow("换一个", 2, 1);
    follow("第257个", 20, 0);
    expect(2, "小火车2", 2, 2);
    assert(!media_has_choices());
}

static void damaged(void)
{
    const char *bad[] = {NULL, "not JSON", "[", "[{}]", "[" MOVIE ",]", "[" MOVIE "]no",
                        "[" MOVIE "," MOVIE "]", "[[]]", "[{\"id\":1,\"x\":[[]]}]",
                        "[{\"id\":1,\"x\":\"\\u0000\"}]", "[{", "[{\"x\":\"\\", "[{\"x\":\"a\"}]"};
    cycle("[" MOVIE "]");
    played(21);
    for (unsigned i=0;i<sizeof bad/sizeof *bad;i++) {
        cycle(bad[i]);
        read_one(21);
    }
    char broken[sizeof MOVIE + 8];
    snprintf(broken,sizeof broken,"[%s]",MOVIE);
    char *asset = strstr(broken,ASSET);
    *asset = '/';
    cycle(broken);
    read_one(21);
    *asset = '0';
    *strstr(broken,"21,") = '-';
    cycle(broken);
    read_one(21);
    for (int i = 1; i <= 2; i++) {
        alloc_failure = i;
        cycle("[]");
        read_one(21);
    }
}

static void recovery(void)
{
    cycle("[]");
    cycle("[" MOVIE "]");
    for (int i=1;i<=4;i++) {
        unsigned char packet[3209];
        special=21;
        response=i;
        int n=link_download("/sync/21/" ASSET,packet,sizeof packet);
        media_capture_begin(21,ASSET,sizeof packet);
        if (n>0) media_capture_write(packet,(size_t)n);
        media_capture_end(n>0);
        expect(2,"磁悬浮",2,21);
        assert(!media_cached_open(21));
    }
    special = response = 0;
    played(21);
    read_one(21);
    size_t restore = free_bytes;
    free_bytes = 4*MIB;
    cycle("[]");
    read_one(21);
    free_bytes = restore;
    largest = 512;
    cycle("[]");
    read_one(21);
    largest = 24*MIB;
    cycle("[]");
}

static void limits(void)
{
    static const char *big = "[{\"id\":21,\"kind\":2,\"name\":\"A\",\"tags\":\"\",\"bytes\":3209000,\"asset\":\"" ASSET "\"}," OTHER "]";
    valid_large = true;
    size_t initial = free_bytes + held_bytes;
    free_bytes = 4*MIB + 640*1024 + 3209000 + sizeof(directory_t) - held_bytes;
    cycle(big);
    uint8_t *packet=malloc(3209000);
    assert(packet && link_download("/sync/21/" ASSET,packet,3209000)==3209000);
    media_capture_begin(21,ASSET,3209000);
    media_capture_write(packet,3209000);
    media_capture_end(true);
    free(packet);
    assert(media_cached_open(21));
    media_cached_close();
    assert(free_bytes >= 4 * MIB);
    cycle("[]"); // capacity reserved for the next refresh
    assert(!media_cached_open(21));
    free_bytes = initial - held_bytes;
    valid_large = false;
}

static void train(const char *snapshot, const char *route, const char *path, const char *paused)
{
    unsigned id = 0;
    assert(sscanf(route, "/sync/%u/", &id) == 1 && id != 0);
    const int before_files = files, before_calls = calls;
    const size_t idle_bytes = held_bytes;
    train_route = route;
    train_file = path;
    cycle(snapshot);
    assert(calls == before_calls + 1 && files == before_files);
    FILE *live=fopen(path,"rb");
    assert(live && fseek(live,0,SEEK_END)==0);
    long len=ftell(live);
    rewind(live);
    assert(len>0);
    media_capture_begin(id,strrchr(route,'/')+1,(size_t)len);
    unsigned char block[4096];
    for (size_t n;(n=fread(block,1,sizeof block,live));) media_capture_write(block,n);
    assert(feof(live) && !ferror(live) && fclose(live)==0);
    media_capture_end(true);
    online = false;
    cycle(paused); // disconnected, so this new catalog cannot yet reach the toy
    expect(2, "我想看小火车", 2, id);
    expect(2, "过山洞", 2, id);
    assert(media_cached_open(id));
    FILE *source = fopen(path, "rb");
    assert(source);
    size_t total = 0;
    uint8_t actual[4093], expected[4093]; // deliberately cross packet boundaries
    for (;;) {
        int n = media_cached_read(actual, sizeof actual);
        assert(n >= 0 && n <= (int)sizeof actual);
        if (!n) break;
        assert(fread(expected, 1, (size_t)n, source) == (size_t)n);
        assert(!memcmp(expected, actual, (size_t)n));
        total += (size_t)n;
    }
    assert(total && fgetc(source) == EOF && !ferror(source) && fclose(source) == 0);
    media_cached_close();
    assert(calls == before_calls + 1 && files == before_files);
    assert(held_bytes == idle_bytes + total);
    online = true;
    cycle(paused);
    expect(2, "小火车", 20, 0);
    assert(!media_cached_open(id) && held_bytes == idle_bytes);
    assert(calls == before_calls + 2 && files == before_files);
    train_route = train_file = NULL;
    printf("train.mp4: synchronized, verified all %zu bytes offline, then revoked and freed PASS\n", total);
}

static bool held, flush_error, results_pending;
bool nand_shutdown_hold(void)
{
    assert(!held);
    if (flush_error) return false;
    held=true;
    return true;
}
void nand_shutdown_release(void) { assert(held); held=false; }
bool learning_shutdown_ready(bool disk) { assert(disk==mounted); return !results_pending; }

static void shutdown_test(void)
{
    // A paired learner has RAM-only answers until a disk or network returns.
    results_pending=true;
    assert(!app_link_begin_shutdown() && !held);
    results_pending=false;
    // Before startup, power-off can take the gate and defer a racing mount.
    assert(app_link_begin_shutdown() && held);
    assert(!app_link_begin_shutdown());
    mounted=true;
    media_sync_start();
    cycle("[]");
    assert(!calls);
    app_link_cancel_shutdown();
    assert(!held);
    cycle("[]");
    assert(calls==1);
    results_pending=true;
    assert(!app_link_begin_shutdown() && !held);
    ready=false; // No owner can persist this deck, so do not wait forever.
    assert(app_link_begin_shutdown());
    app_link_cancel_shutdown();
    ready=true;
    results_pending=false;
    flush_error=true;
    assert(!app_link_begin_shutdown() && !held);
    flush_error=false;
    assert(app_link_begin_shutdown() && held);
    app_link_cancel_shutdown();
    cycle("[]");
    assert(calls==2);
    puts("Shutdown gate, flush retry and sync resume PASS");
}

int main(int argc, char **argv)
{
    if (getenv("SHUTDOWN")) {shutdown_test();return 0;}
    if (getenv("DEMAND")) {demand_test();return 0;}
    boot=getenv("EARLY_BOOT");
    if (boot) {startup_test();return 0;}
    if (getenv("RETRY_WARM")) {retry_test();return 0;}
    if (getenv("HOT_CACHE")) {hot_cache_test();return 0;}
    if (getenv("COLD_START")) {disk_test();return 0;}
    unsigned empty=0;
    assert(!app_link_movies(&empty, 1) && !app_link_gallery_revision());
    initial();
    movie_snapshot_test();
    assert(app_link_movie(0,0)==21 && app_link_movie(21,1)==22);
    assert(app_link_movie(22,-1)==21 && app_link_movie(21,-1)==25);
    assert(app_link_movie(25,1)==21 && app_link_movie(777,1)==21);
    search();
    offline_selection();
    choices();
    removal();
    full_directory_choices();
    damaged();
    recovery();
    limits();
    assert(argc == 5);
    train(argv[1], argv[2], argv[3], argv[4]);
    puts("PSRAM directory, cache, pinning and recovery PASS");
}

void audio_card_sync(bool disk) { (void)disk; assert(!app_link_begin_shutdown()); }
void recording_sync_step(bool disk) { (void)disk; assert(!app_link_begin_shutdown()); }
void learning_sync_step(bool disk) { (void)disk; assert(!app_link_begin_shutdown()); }

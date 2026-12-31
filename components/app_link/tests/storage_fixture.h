// SPDX-License-Identifier: Apache-2.0
// Disk operations for the sync test. A fresh process can start from an old catalog.
bool link_playing(void) { return streaming; }
static bool mounted, saved, broken, has_data, opened, interrupt_write, ok_to_save=true;
static size_t got, cursor, fetches;
static unsigned char bytes_on_disk[3209];

bool media_store_start(void) { assert(!app_link_begin_shutdown()); return mounted; }
size_t media_store_budget(void)
{
    static unsigned checked;
    assert(directory_ready >= checked && directory_ready); // The directory is live before any background fills.
    checked = directory_ready;
    return mounted ? 10000 : 0;
}
int media_store_load(char *json,size_t capacity)
{
    if (!saved) return -1;
    return snprintf(json,capacity,"[%s]",MOVIE);
}
bool media_store_save(const char *json,size_t bytes)
{
    assert(mounted && bytes==strlen(json));
    if (!ok_to_save) return false;
    saved=strcmp(json,"[]")!=0;
    return true;
}
void media_store_prune(bool (*keep)(const char *,size_t,void *),void *ctx)
{
    if (!opened && !keep(ASSET,sizeof bytes_on_disk,ctx)) has_data=false;
}
bool media_store_has(const char *asset,size_t size)
{
    return has_data && !strcmp(asset,ASSET) && size==sizeof bytes_on_disk;
}
bool media_store_begin(const char *asset,size_t size)
{
    got=0;
    return !strcmp(asset,ASSET) && size==sizeof bytes_on_disk;
}
bool media_store_write(const void *data,size_t size)
{
    assert(!app_link_begin_shutdown());
    assert(got+size<=sizeof bytes_on_disk);
    memcpy(bytes_on_disk+got,data,size);
    got+=size;
    if (interrupt_write) streaming=true;
    return true;
}
bool media_store_finish(bool commit)
{
    has_data=commit && got==sizeof bytes_on_disk;
    return has_data;
}
bool media_store_open(const char *asset,size_t size)
{
    if (opened || !media_store_has(asset,size)) return false;
    opened=true;
    cursor=0;
    return true;
}
int media_store_read(void *data,size_t size)
{
    assert(opened);
    if (size>sizeof bytes_on_disk-cursor) size=sizeof bytes_on_disk-cursor;
    memcpy(data,bytes_on_disk+cursor,size);
    cursor+=size;
    return (int)size;
}
void media_store_close(void) { assert(opened); opened=false; }

bool link_fetch(const char *path,size_t size,bool (*sink)(const void *,size_t))
{
    ++fetches;
    unsigned char packet[3209];
    assert(size==sizeof packet && link_download(path,packet,size)==(int)size);
    if (broken) packet[3208]=0;
    for(size_t at=0;at<size;++at) if (!sink(packet+at,1)) return false;
    return true;
}

static void disk_test(void)
{
    mounted=true;
    saved=true;
    has_data=true;
    bytes_on_disk[4]=21;
    online=false;
    media_sync_start();
    cycle(NULL);
    assert(!calls && !fetches && app_link_movie(0,0)==21);
    read_one(21);
    free_bytes=4*MIB + 640*1024; // enough to swap the catalog, no extra video room
    online=true;
    cycle("[" MOVIE "]");
    assert(!fetches && !files);
    read_one(21);
    cycle("[]");
    assert(!has_data && !saved && !media_cached_open(21));
    cycle("[" MOVIE "]");
    assert(!fetches);
    media_capture_begin(21,"",sizeof bytes_on_disk);
    media_capture_write(bytes_on_disk,sizeof bytes_on_disk);
    media_capture_end(true);
    broken=true;
    cycle("[" MOVIE "]");
    assert(fetches==1 && !has_data);
    broken=false;
    cycle("[" MOVIE "]");
    assert(saved && has_data && fetches==2);
    read_one(21);
    cycle("[" MOVIE "]");
    assert(fetches==2);
    streaming=true;
    int requests=calls;
    cycle("[]");
    assert(has_data && calls==requests);
    streaming=false;
    ok_to_save=false;
    cycle("[]");
    assert(app_link_movie(0,0)==0 && !media_cached_open(21));
    puts("reboot without network, streaming validation, reuse and revocation PASS");
}

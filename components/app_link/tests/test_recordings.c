// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "key.h"
#define RECEIPT_PATH "ack"
#define heap_caps_malloc(n,flags) malloc(n)
#define heap_caps_free(p) free(p)
#define ESP_LOGW(...) ((void)0)
#undef ESP_LOGI
#define ESP_LOGI(...) ((void)0)
#include "recording_sync.c"

static int count, attempts, reads;
static bool ready, online, playing, accepted, broken, permitted;
int link_download(const char *path,void *dst,size_t capacity)
{
    assert(!strcmp(path,"/recordings/permission") && capacity>=5);
    memcpy(dst,permitted ? "allow" : "deny!",5);
    return 5;
}
static char ids[6][33];
static unsigned shift;
uint32_t app_media_message_identity(unsigned ordinal) { return ordinal+1+shift; }
int app_media_message_count(void) { return count; }
bool app_media_messages_ready(void) { return ready; }
bool app_link_online(void) { return online; }
bool link_playing(void) { return playing; }
const char *link_key_hex(void) { return "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"; }
size_t app_media_message_export(unsigned ordinal,int16_t *data,size_t capacity)
{
    assert(capacity>=320000 && ordinal<(unsigned)count);
    ++reads;
    if (broken) return 0;
    data[0]=123;
    data[1]=45;
    return 2;
}
int psa_hash_compute(int alg,const uint8_t *src,size_t n,uint8_t *out,size_t size,size_t *used)
{
    assert(alg==PSA_ALG_SHA_256 && size==32);
    memset(out,0,size);
    for (size_t i=0;i<n;i++) out[i%16]^=src[i];
    *used=size;
    return PSA_SUCCESS;
}
bool link_upload_recording(const char *id,const void *data,size_t bytes)
{
    assert(bytes==4 && *(const int16_t *)data==123);
    assert(strlen(id)==32 && attempts<6);
    strcpy(ids[attempts++],id);
    return accepted;
}
int main(void)
{
    char receipt[33];
    assert(!recording_id(0,receipt));
    count=2;
    recording_sync_step(true);
    ready=true;
    recording_sync_step(true);
    online=playing=true;
    recording_sync_step(true);
    assert(!reads);
    playing=false;
    recording_sync_step(true);
    assert(!reads && !attempts);
    permitted=true;
    archive.wait=0;
    recording_sync_step(true);
    assert(attempts==1);
    accepted=true;
    for(int i=0;i<50;i++) recording_sync_step(true);
    assert(attempts==3 && strcmp(ids[0],ids[1]) && !strcmp(ids[0],ids[2]));
    assert(recording_id(0,receipt) && !strcmp(receipt,ids[0]));
    assert(!recording_id(3,receipt) && !recording_id(1024,receipt));
    free(archive.receipts);
    memset(&archive,0,sizeof archive);
    online=false;
    recording_sync_step(true);
    assert(attempts==3);
    assert(recording_id(0,receipt) && !strcmp(receipt,ids[0]));
    online=true;
    count=3;
    broken=true;
    recording_sync_step(true);
    assert(attempts==3);
    assert(recording_id(0,receipt) && !strcmp(receipt,ids[0]));
    broken=false;
    for(int i=0;i<50;i++) recording_sync_step(true);
    assert(attempts==4);
    // If an older physical record becomes unreadable, a fourth item must not
    // inherit any earlier receipt when its gallery ordinal moves to 0.
    assert(recording_id(0,receipt) && !strcmp(receipt,ids[0]));
    assert(!recording_id(3,receipt) && !recording_id(1024,receipt));
    free(archive.receipts);
    memset(&archive,0,sizeof archive);
    count=1;
    shift=3;
    recording_sync_step(true);
    assert(attempts==5 && strcmp(ids[4],ids[0]));
    return 0;
}

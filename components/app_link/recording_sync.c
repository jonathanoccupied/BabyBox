// SPDX-License-Identifier: Apache-2.0
#include "link_internal.h"
#include "app_media.h"
#include "app_link.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "psa/crypto.h"
#include "mbedtls/platform_util.h"
#include <stdio.h>
#include <stdatomic.h>
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
static portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
#define LOCK() portENTER_CRITICAL(&guard)
#define UNLOCK() portEXIT_CRITICAL(&guard)
#else
#define LOCK() ((void)0)
#define UNLOCK() ((void)0)
#endif
#include <string.h>

#ifndef RECEIPT_PATH
#define RECEIPT_PATH "/nand/xiaote/recordings.ack"
#endif

// The media sync worker is the only reader/writer. Recordings are append-only
// and numbered oldest first, independent of the newest-first gallery.
enum { MAX_RECORDS=1024, MAX_COUNT=20*16000, RETRY_TICKS=5 };
typedef struct {
    uint32_t magic;
    uint8_t owner[32];
    uint32_t physical[MAX_RECORDS];
    uint8_t ids[MAX_RECORDS][16];
    uint8_t digest[32];
} receipts_t;

static struct {
    receipts_t *receipts;
    atomic_bool published;
    unsigned cursor,wait,checked;
    bool loaded;
} archive;

static bool digest(const void *data,size_t bytes,uint8_t *out)
{
    size_t used=0;
    return psa_hash_compute(PSA_ALG_SHA_256,data,bytes,out,32,&used)==PSA_SUCCESS && used==32;
}

bool recording_owner_digest(uint8_t owner[32])
{
    const char *key=link_key_hex();
    return key && strlen(key)==64 && digest(key,64,owner);
}

static void load_receipts(void)
{
    archive.loaded=true;
    FILE *f=fopen(RECEIPT_PATH,"rb");
    if (!f) return;
    receipts_t *r=archive.receipts;
    uint8_t check[32];
    bool ok=fread(r,1,sizeof *r,f)==sizeof *r && r->magic==0x58545232 &&
        digest(r,offsetof(receipts_t,digest),check) && !memcmp(check,r->digest,sizeof check) &&
        recording_owner_digest(check) && !memcmp(check,r->owner,sizeof check);
    if (fclose(f) || !ok) memset(r,0,sizeof *r);
    // A missing or torn checkpoint triggers a safe retry, never data removal.
}

static bool persist(void)
{
    receipts_t *r=archive.receipts;
    r->magic=0x58545232;
    if (!recording_owner_digest(r->owner) || !digest(r,offsetof(receipts_t,digest),r->digest)) return false;
    FILE *f=fopen(RECEIPT_PATH ".tmp","wb");
    if (!f) return false;
    bool ok=fwrite(r,1,sizeof *r,f)==sizeof *r && fflush(f)==0;
    return fclose(f)==0 && ok && rename(RECEIPT_PATH ".tmp",RECEIPT_PATH)==0;
}

static void hex_id(const uint8_t hash[16],char id[33])
{
    static const char digits[]="0123456789abcdef";
    for (int i=0;i<16;i++) {
        id[i*2]=digits[hash[i]>>4];
        id[i*2+1]=digits[hash[i]&15];
    }
    id[32]=0;
}

// These opaque identifiers are only for the paired preview worker.
bool recording_id(unsigned ordinal,char id[33])
{
    if (ordinal>=MAX_RECORDS || !atomic_load(&archive.published)) return false;
    uint8_t hash[16];
    LOCK();
    uint32_t physical=archive.receipts->physical[ordinal];
    memcpy(hash,archive.receipts->ids[ordinal],sizeof hash);
    UNLOCK();
    if (!physical || physical!=app_media_message_identity(ordinal)) return false;
    hex_id(hash,id);
    return true;
}

static bool upload(unsigned ordinal,uint32_t physical,uint8_t result[16])
{
    struct payload {
        uint8_t identity[64];
        uint32_t physical;
        int16_t samples[MAX_COUNT];
    };
    const char *key=link_key_hex();
    if (!key || strlen(key)!=64) return false;
    struct payload *p=heap_caps_malloc(sizeof *p,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!p) return false;
    size_t n=app_media_message_export(ordinal,p->samples,MAX_COUNT);
    bool ok=false;
    if (n && n<=MAX_COUNT && !link_playing()) {
        memcpy(p->identity,key,64);
        p->physical=physical;
        uint8_t hash[32];
        if (digest(p,offsetof(struct payload,samples)+n*2,hash)) {
            char id[33];
            hex_id(hash,id);
            memcpy(result,hash,16);
            ok=link_upload_recording(id,p->samples,n*2);
        }
    }
    mbedtls_platform_zeroize(p,sizeof *p);
    heap_caps_free(p);
    return ok;
}

void recording_sync_step(bool disk)
{
    if (!app_media_messages_ready() || link_playing()) return;
    if (archive.wait) { --archive.wait; return; }
    int count=app_media_message_count();
    if (count<=0 || count>MAX_RECORDS || archive.checked==(unsigned)count) return;
    if (!link_key_hex() || strlen(link_key_hex())!=64) return;
    if (!archive.receipts) {
        archive.receipts=heap_caps_malloc(sizeof(receipts_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if (!archive.receipts) return;
        memset(archive.receipts,0,sizeof(receipts_t));
        if (disk) load_receipts();
        atomic_store(&archive.published,true);
    }
    if (!app_link_online()) return;
    for (int i=0;i<count;i++) {
        unsigned id=archive.cursor%(unsigned)count;
        archive.cursor=id+1;
        uint32_t physical=app_media_message_identity(id);
        if (physical && archive.receipts->physical[id]==physical) continue;
        // Preflight every transfer, including retries. A missing or older
        // server never grants access. Do this before exporting any audio.
        char permission[8];
        if (link_download("/recordings/permission",permission,sizeof permission)!=5 ||
            memcmp(permission,"allow",5) || link_playing()) {
            archive.cursor=id;
            archive.wait=RETRY_TICKS;
            return;
        }
        uint8_t hash[16];
        if (!physical || !upload(id,physical,hash)) {
            archive.wait=RETRY_TICKS;
            ESP_LOGW("xiaote_backup","Recording backup deferred");
            return;
        }
        LOCK();
        archive.receipts->physical[id]=physical;
        memcpy(archive.receipts->ids[id],hash,16);
        UNLOCK();
        if (disk && !persist()) ESP_LOGW("xiaote_backup","Receipt checkpoint unavailable");
        ESP_LOGI("xiaote_backup","Saved recording %u",id+1);
        return; // Never queue a burst while the foreground may need the radio.
    }
    archive.checked=(unsigned)count;
}

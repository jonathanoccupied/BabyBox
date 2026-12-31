// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "levels.h"
#ifdef ESP_PLATFORM
#include "nvs.h"
#endif

// Advanced worlds freeze on success. Do not count intermediate matches
// while a lever is settling or a puppet is passing through the outline.
static inline bool lab_earned(const lab_t *g)
{
    if (!g->solved || g->page==LAB_MENU || g->family.enabled) return false;
    if (advanced(g) || g->page==LAB_BALL || g->page==LAB_WATER) return true;
    return !g->active && !(g->held && g->drag);
}

// One bitmap per world, independent of reading records and network accounts.
// A zero page restores all five. Writes merge with storage so a failed read
// on startup cannot erase earlier awards. The simulator keeps session state.
static inline bool lab_progress(uint32_t *masks,int page)
{
#if defined(ESP_PLATFORM) || defined(LAB_NVS)
    nvs_handle_t h;
    if (nvs_open("xt_labs",NVS_READWRITE,&h)!=ESP_OK) return false;
    esp_err_t err=ESP_OK;
    for (int i=1;i<=LAB_ENGINEER;i++) {
        if (page && i!=page) continue;
        char key[]={'w',(char)('0'+i),0};
        uint32_t saved=0;
        err=nvs_get_u32(h,key,&saved);
        if (err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND) break;
        masks[i]|=saved&((1u<<lab_limit(i))-1);
        err=ESP_OK;
        if (page) {
            err=nvs_set_u32(h,key,masks[i]);
            if (err==ESP_OK) err=nvs_commit(h);
            break;
        }
    }
    nvs_close(h);
    return err==ESP_OK;
#else
    (void)masks; (void)page;
    return true;
#endif
}

// One explicit handoff overwrites this card, never a level bitmap. Host
// controllers retain it for the session. No audio, identity or wall clock.
static inline bool lab_card(uint32_t *card,bool write)
{
#if defined(ESP_PLATFORM) || defined(LAB_NVS)
    nvs_handle_t h;
    if (nvs_open("xt_labs",NVS_READWRITE,&h)!=ESP_OK) return false;
    esp_err_t err;
    if (write) {
        err=nvs_set_u32(h,"family",*card);
        if (err==ESP_OK) err=nvs_commit(h);
    } else {
        err=nvs_get_u32(h,"family",card);
        if (err==ESP_ERR_NVS_NOT_FOUND) { *card=0; err=ESP_OK; }
    }
    nvs_close(h);
    return err==ESP_OK;
#else
    (void)card; (void)write;
    return true;
#endif
}

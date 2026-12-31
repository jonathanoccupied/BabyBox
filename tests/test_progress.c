// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
typedef int nvs_handle_t;
typedef int esp_err_t;
enum { ESP_OK, ESP_ERR_NVS_NOT_FOUND, NVS_READWRITE };
static uint32_t stored[5],card;
static int error,commits;
static int nvs_open(const char *key,int mode,int *h)
{
    assert(!strcmp(key,"xt_labs") && mode==NVS_READWRITE);
    *h=4; return error==1;
}
static int nvs_get_u32(int h,const char *key,uint32_t *n)
{
    assert(h==4);
    if (error==2) return 2;
    if (!strcmp(key,"family")) *n=card;
    else { assert(key[1]>='1' && key[1]<='5'); *n=stored[key[1]-'1']; }
    return *n ? 0 : ESP_ERR_NVS_NOT_FOUND;
}
static int nvs_set_u32(int h,const char *key,uint32_t n)
{
    assert(h==4);
    if (error==3) return 3;
    if (!strcmp(key,"family")) card=n;
    else stored[key[1]-'1']=n;
    return 0;
}
static int nvs_commit(int h) { assert(h==4); commits++; return error==4; }
static void nvs_close(int h) { assert(h==4); }
#define LAB_NVS 1
#include "lab/progress.h"
int main(void)
{
    lab_t g={.page=LAB_SHADOW,.level=2,.active=true,.solved=true};
    assert(!lab_earned(&g));
    g.active=false; g.held=true; g.drag=1;
    assert(!lab_earned(&g));
    g.page=LAB_BALANCE; g.active=true; g.held=false;
    assert(!lab_earned(&g));
    g.level=4; g.held=true;
    assert(lab_earned(&g));
    uint32_t masks[6]={0};
    assert(lab_progress(masks,0));
    stored[0]=1;
    masks[1]=2;
    assert(lab_progress(masks,1) && stored[0]==3 && commits==1);
    memset(masks,0,sizeof masks);
    stored[4]=UINT32_MAX;
    assert(lab_progress(masks,0) && masks[1]==3 && masks[5]==32767);
    for (error=1;error<=4;error++) assert(!lab_progress(masks,1));
    uint32_t saved=0;
    error=0;
    assert(lab_card(&saved,false) && !saved);
    saved=0x01000199;
    assert(lab_card(&saved,true) && card==saved && stored[0]==3);
    saved=0;
    assert(lab_card(&saved,false) && saved==card);
    for (error=1;error<=4;error++) assert(!lab_card(&saved,error>=3));
    puts("Lab NVS progress, merge, bounds, restore and faults PASS");
}

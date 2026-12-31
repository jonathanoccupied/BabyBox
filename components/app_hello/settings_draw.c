// SPDX-License-Identifier: Apache-2.0
#include "settings.h"
#include "reading/drawing.h"
#include <stdio.h>

enum { TEAL=RGB(0x09ac9d), ORANGE=RGB(0xff9635), GRAY=RGB(0xe2edef), SLATE=RGB(0x466482) };

typedef struct { canvas_t p; const caption_t *font; } sheet_t;

static void label(sheet_t v,int x,int y,const char *text,int fg,int bg)
{
    caption_label(v.font,v.p,x,y-12,480-x,24,text,fg,bg,LABEL_BOLD);
}

static void arrow(canvas_t p,int y)
{
    line(p,414,y-10,424,y,2,SLATE);
    line(p,414,y+10,424,y,2,SLATE);
}

static void wifi(canvas_t p,int x,int y,int scale)
{
    for (int i=1;i<=2;i++) {
        int r=10*i;
        for (int j=-r;j<=r;j++)
            disk(p,x+j*scale,y+(j*j/(2*r)-r-4)*scale,2*scale,TEAL);
    }
    disk(p,x,y,4*scale,TEAL);
}

static void slider(sheet_t v,int y,const char *name,int value,int min,int max,int color)
{
    int x=128+(value-min)*226/(max-min);
    char number[12];
    snprintf(number,sizeof number,"%d",value);
    label(v,46,y,name,INK,WHITE);
    line(v.p,128,y,354,y,6,GRAY);
    line(v.p,128,y,x,y,6,color);
    disk(v.p,x,y,19,color);
    disk(v.p,x,y,9,WHITE);
    label(v,value==100 ? 390 : 396,y,number,INK,WHITE);
}

static void network(sheet_t v,const settings_t *s)
{
    disk(v.p,240,163,64,SOFT);
    wifi(v.p,240,188,2);
    label(v,107,264,"将重启进入 Vibe Mode",INK,CREAM);
    label(v,117,306,s->error ? "切换失败，请再试试" : "连好网络，再打开 BabyBox",
          s->error ? CORAL : SLATE,CREAM);
    box(v.p,30,363,148,80,34,WHITE);
    box(v.p,192,363,258,80,34,TEAL);
    label(v,80,403,"取消",INK,WHITE);
    label(v,261,403,"去设置网络",WHITE,TEAL);
}

void settings_draw(const settings_t *s,uint16_t *p,const caption_t *font)
{
    sheet_t v={p,font};
    box(p,0,0,480,480,0,CREAM);
    disk(p,58,60,37,GUIDE);
    disk(p,58,55,37,WHITE);
    line(p,42,55,73,55,4,INK);
    line(p,42,55,55,42,4,INK);
    line(p,42,55,55,68,4,INK);
    label(v,192,55,s->wifi ? "更换网络" : "BabyBox",INK,CREAM);
    if (s->wifi) { network(v,s); return; }
    box(p,381,30,66,48,18,ORANGE);
    label(v,400,54,"AI",WHITE,ORANGE);
    for (int i=0;i<4;i++) box(p,24,106+86*i,432,77,24,WHITE);
    wifi(p,69,156,1);
    label(v,110,144,"Wi-Fi",INK,WHITE);
    label(v,311,144,s->online ? "已连接" : "未连接",s->online ? TEAL : SLATE,WHITE);
    arrow(p,144);
    slider(v,230,"音量",s->value.volume,1,85,TEAL);
    slider(v,316,"亮度",s->value.brightness,20,100,ORANGE);
    label(v,46,402,"自动息屏",INK,WHITE);
    int t=s->value.timeout;
    label(v,300,402,t==30 ? "30 秒" : t==60 ? "1 分钟" : t==180 ? "3 分钟" : "关闭",INK,WHITE);
    arrow(p,402);
    if (s->error) label(v,156,460,"设置未能保存",CORAL,CREAM);
    else if (t) label(v,52,458,"电池供电时，息屏 10 分钟后关机",SLATE,CREAM);
}

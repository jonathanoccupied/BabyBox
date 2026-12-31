// SPDX-License-Identifier: Apache-2.0
#include "audio_rows.h"
#include <stdio.h>
#include <string.h>

// Match the amber headphones and the mint recorder on the home screen.
#define RGB(c) (uint16_t)((((c)>>8)&0xf800)|(((c)>>5)&0x07e0)|(((c)>>3)&0x001f))
enum { LEFT=112, RIGHT=444, RETRY=350, WHITE=0xffff };
typedef struct {
    uint16_t paper, edge, title, secondary, disk, shadow, track, fill;
} palette_t;

static const palette_t songs[]={
    {RGB(0xfff8e9),RGB(0xefdcbc),RGB(0x512c48),RGB(0x815457),
     RGB(0xff754e),RGB(0xe4553b),RGB(0xe6cfb4),RGB(0xffebc9)},
    {RGB(0xffdb72),RGB(0xf4af46),RGB(0x43223f),RGB(0x733836),
     RGB(0x643855),RGB(0x482438),RGB(0xe4a949),RGB(0xfff4ce)},
};
static const palette_t voices[]={
    {RGB(0xe7fbf5),RGB(0xb6dfd7),RGB(0x153d4b),RGB(0x35616b),
     RGB(0x23b79e),RGB(0x118978),RGB(0x65b9b2),RGB(0x196276)},
    {RGB(0x89ebce),RGB(0x43c3ad),RGB(0x103b4c),RGB(0x205362),
     RGB(0x195367),RGB(0x103c50),RGB(0x47b79f),RGB(0x144761)},
};

static void box(uint16_t *p,int x,int y,int w,int h,int radius,uint16_t color)
{
    for (int row=0;row<h;row++) {
        int edge=0;
        int d=row<h/2 ? row : h-1-row;
        if (d<radius) {
            int dy=radius-d-1, dx=0;
            while (dx*dx+dy*dy<radius*radius) dx++;
            edge=radius-dx;
            if (radius<=4 && d==0 && radius>1) edge=radius/2;
        }
        uint16_t *dst=p+(y+row)*WIDTH+x;
        for (int i=edge;i<w-edge;i++) dst[i]=color;
    }
}

static void transport(uint16_t *p,int y,const palette_t *colors,bool playing)
{
    int x=63;
    box(p,x-32,y-30,64,64,32,colors->shadow);
    box(p,x-32,y-34,64,64,32,colors->disk);
    y-=2;
    if (playing) {
        box(p,x-11,y-13,8,26,4,WHITE);
        box(p,x+3,y-13,8,26,4,WHITE);
        return;
    }
    // Rounded play glyph, optically centered in the disk.
    static const uint8_t widths[]={24,24,23,22,20,19,17,15,13,12,10,8,6,4};
    for (int i=-13;i<=13;i++) {
        int d=i<0 ? -i : i;
        int inset=d==13 ? 2 : d==12 ? 1 : 0;
        box(p,x-8+inset,y+i,widths[d]-inset,1,0,WHITE);
    }
}

static void waveform(uint16_t *pixels,int y,const audio_row_t *row,int progress,const palette_t *colors)
{
    int peak=0;
    for (int i=0;i<48;i++) {
        if (peak<row->info.peaks[i]) peak=row->info.peaks[i];
    }
    if (!peak) {
        box(pixels,LEFT,y-2,RIGHT-LEFT,4,2,colors->track);
        if (progress) box(pixels,LEFT,y-2,progress,4,progress<4 ? 0 : 2,colors->fill);
        return;
    }
    for (int i=0;i<48;i++) {
        int h=6+row->info.peaks[i]*26/peak;
        int x=LEFT+7*i;
        uint16_t color=x<LEFT+progress ? colors->fill : colors->track;
        box(pixels,x,y-h/2,5,h,2,color);
    }
}

static void heading(const caption_t *font,uint16_t *pixels,const audio_row_t *row,
                    unsigned clip,bool voice,int y,const palette_t *colors)
{
    const app_link_audio_t *a=&row->info;
    char label[48],duration[20]="--:--";
    if (a->ms) {
        unsigned seconds=(a->ms-1)/1000+1;
        snprintf(duration,sizeof duration,"%u:%02u",seconds/60,seconds%60);
    }
    int w=((int)strlen(duration)-1)*TIME_DIGIT+TIME_COLON;
    caption_label(font,pixels,RIGHT-w,y+21,w,24,duration,colors->secondary,colors->paper,LABEL_TIME);
    const char *text=voice && (a->text[0] || clip>=RECORDING_BASE) ? a->text : a->title;
    if (!*text && clip>=RECORDING_BASE) {
        snprintf(label,sizeof label,"本机留言 %u",clip-RECORDING_BASE);
        text=label;
    }
    if (!*text) text=voice ? "等待转写" : "正在加载";
    caption_label(font,pixels,LEFT,y+20,RIGHT-w-LEFT-12,24,text,colors->title,colors->paper,LABEL_BOLD);
}

static void badge(const caption_t *font,uint16_t *pixels,int y,const audio_row_t *row,
                  const palette_t *colors)
{
    const char *format=row->info.format[0] ? row->info.format : "音频";
    int width=row->info.format[0] ? (int)strlen(format)*12 : 36;
    if (width>48) width=48;
    box(pixels,LEFT,y-15,66,30,12,colors->fill);
    caption_label(font,pixels,LEFT+(66-width)/2,y-9,width,18,format,
                  colors->secondary,colors->fill,LABEL_REGULAR);
}

static void timeline(uint16_t *pixels,int y,const audio_row_t *row,const palette_t *colors)
{
    int x=LEFT+84;
    int full=RIGHT-x, n=(int)(row->position*full/1000);
    box(pixels,x-7,y-7,full+14,14,0,colors->paper);
    box(pixels,x,y-4,full,8,4,colors->track);
    if (n>0) box(pixels,x,y-4,n,8,n<8 ? n/2 : 4,colors->disk);
    if (row->active) box(pixels,x+n-7,y-7,14,14,7,colors->disk);
}

bool audio_row(audio_row_t *row,const audio_player_t *player,unsigned i,unsigned clip,
               bool voice,uint16_t *pixels,bool init)
{
    unsigned now=port_now();
    bool dirty=init;
    if (init) *row=(audio_row_t){0};
    if (init || (!row->loaded && now-row->checked>=RETRY)) {
        app_link_audio_t data={0};
        row->loaded=port_audio(clip,&data);
        data.title[sizeof data.title-1]=data.format[sizeof data.format-1]=data.text[sizeof data.text-1]=0;
        if (memcmp(&data,&row->info,sizeof data)) {
            row->info=data;
            dirty=true;
        }
        row->checked=now;
    }
    bool current=player->clip==clip;
    unsigned saved=voice || current ? 0 : music_saved_ms(&player->music,clip,&row->info);
    bool active=current || (saved && player->music.focus==clip);
    bool paused=active && (!current || player->paused || player->ended);
    unsigned position=0;
    if ((current || saved) && row->info.ms) {
        unsigned ms=current ? port_position(player->token) : saved;
        if (current && ms<player->start_ms) ms=player->start_ms;
        if (current && player->ended) ms=row->info.ms;
        position=ms>=row->info.ms ? 1000 : (unsigned)((uint64_t)ms*1000/row->info.ms);
    }
    dirty|=row->active!=active || row->paused!=paused;
    // Redraw only when a bar changes, and keep the font atlas and card
    // decoration out of the normal playback path.
    unsigned steps=voice ? RIGHT-LEFT : RIGHT-(LEFT+84);
    if (!dirty && row->position*steps/1000==position*steps/1000) return false;
    row->active=active;
    row->paused=paused;
    row->position=position;
    int y=ROW_Y+(int)i*ROW_PITCH;
    const palette_t *colors=voice ? &voices[active] : &songs[active];
    if (dirty) {
        box(pixels,ROW_X,y,ROW_W,ROW_H,ROW_RADIUS,colors->edge);
        box(pixels,ROW_X,y,ROW_W,ROW_H-3,ROW_RADIUS,colors->paper);
        transport(pixels,y+54,colors,active && !paused);
        heading(player->font,pixels,row,clip,voice,y,colors);
        if (!voice) badge(player->font,pixels,y+73,row,colors);
    }
    if (voice) waveform(pixels,y+73,row,(int)position*(RIGHT-LEFT)/1000,colors);
    else timeline(pixels,y+73,row,colors);
    return true;
}

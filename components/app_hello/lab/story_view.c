// SPDX-License-Identifier: Apache-2.0
#include "../controller.h"
#include "../reading/drawing.h"
#include <string.h>

// Match the offline narration. A clipped or unavailable cue never hides the choices.
static const char *const lines[]={
    "星星掉进纸船。去灯塔，还是找小鸭？",
    "灯塔没亮。刮风，还是起雾？",
    "小鸭迷路了。刮风，还是起雾？",
    "风好大！用叶帆，还是请红鱼？",
    "雾好浓！摇铃铛，还是跟萤火虫？",
    "叶帆鼓起来。留在岸边，还是上天？",
    "红鱼推小船。留在岸边，还是上天？",
    "铃铛响了。留在岸边，还是上天？",
    "萤火虫带路。留在岸边，还是上天？",
    "星星点亮灯塔，小船靠岸了！",
    "星星照亮小窝，小鸭回家了！",
    "星星飞上天，小船跟着星光靠岸。",
    "星星映在水里，小鸭跟着倒影回家。",
};

static void center(const caption_t *font,canvas_t p,int x,int y,int size,
                   const char *text,int fg,int bg)
{
    int width=(int)strlen(text)/3*size;
    caption_label(font,p,x-width/2,y-size/2,width,size,text,fg,bg,LABEL_BOLD);
}

static void nav(const story_t *s,canvas_t p)
{
    disk(p,51,49,33,s->pressed==STORY_HOME ? SUN:CREAM);
    line(p,35,49,51,34,3,INK);
    line(p,51,34,67,49,3,INK);
    box(p,39,48,25,16,3,INK);
    box(p,48,53,7,12,1,s->pressed==STORY_HOME ? SUN:CREAM);
    if (s->stage) {
        disk(p,127,49,28,s->pressed==STORY_PREVIOUS ? SUN:CREAM);
        line(p,113,49,139,49,3,INK);
        line(p,113,49,124,38,3,INK);
        line(p,113,49,124,60,3,INK);
    }
    disk(p,429,49,33,s->pressed==STORY_SPEAK ? SUN:CREAM);
    box(p,409,42,12,15,2,INK);
    for (int i=0;i<11;++i) line(p,419+i,42-i,419+i,56+i,0,INK);
    for (int i=0;i<=6;i+=6) {
        line(p,436+i,42-i,439+i,49,2,INK);
        line(p,436+i,56+i,439+i,49,2,INK);
    }
    if (s->failed) line(p,411,65,446,33,3,CORAL);
}

void story_draw(const story_t *s,const caption_t *font,uint16_t *p)
{
    static const char *const choices[][2]={
        {"去灯塔","找小鸭"},{"刮大风","起浓雾"},{"举叶帆","请红鱼"},
        {"摇铃铛","跟萤火虫"},{"点亮灯塔","飞上天"},{"照亮小窝","飞上天"},
        {"换个结局","从头再讲"}
    };
    unsigned row=s->stage;
    if (row==2) row+=(s->path>>1)&1;
    else if (row==3) row=4+(s->path&1);
    else if (row==4) row=6;
    int pressed=s->pressed==STORY_LEFT ? 0 : s->pressed==STORY_RIGHT ? 1 : -1;
    story_art(p,s->stage,s->path,s->frame,pressed);
    nav(s,p);
    const int navy=RGB(0x232455);
    box(p,163,13,155,65,26,navy);
    center(font,p,240,35,23,"纸船送星星",CREAM,navy);
    for (int i=0;i<5;i++)
        disk(p,196+22*i,61,s->stage==(unsigned)i ? 6:4,s->stage>=(unsigned)i ? SUN:RGB(0x66669e));
    box(p,30,279,420,46,22,navy);
    center(font,p,240,302,22,lines[story_prompt(s)],WHITE,navy);
    center(font,p,127,436,23,choices[row][0],INK,CREAM);
    center(font,p,353,436,23,choices[row][1],INK,CREAM);
}

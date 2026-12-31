// SPDX-License-Identifier: Apache-2.0
#include "gallery.h"
#include "lab/lab.h"
#include <string.h>

enum {
    CARD=224, CORNER=17, GAP=8, RIM=2, LEFT=(WIDTH-2*CARD-GAP)/2, TOP=16,
    RETRY_MS=240, TILE_MS=80, DRAG_THRESHOLD=60, SETTLE_BASE_MS=90, SETTLE_EXTRA_MS=110,
    BACKGROUND=0x10c3, MUTED=0x4269, WHITE=0xffff, GOLD=0xfecd
};
static const action_t kinds[]={VIDEO,MUSIC,PHOTO,LISTEN};
enum { KIND_COUNT=sizeof kinds/sizeof *kinds };
_Static_assert(TOP+2*CARD+GAP+RIM<=HEIGHT && LEFT>=RIM,"gallery bounds");

static bool audio(action_t kind) { return kind==MUSIC || kind==LISTEN; }

static int card_x(unsigned cell) { return LEFT+(int)(cell%2)*(CARD+GAP); }
static int card_y(unsigned cell) { return TOP+(int)(cell/2)*(CARD+GAP); }

static unsigned local_count(action_t kind)
{
    unsigned n=kind==LISTEN ? port_messages() : 0;
    return n>RECORDING_LIMIT ? RECORDING_LIMIT : n;
}

static void read_list(gallery_list_t *list,action_t kind)
{
    list->kind=kind;
    list->local=local_count(kind);
    list->count=list->local+port_items(kind,list->ids,GALLERY_LIMIT);
}

// A range represents all local recordings without allocating 1,024 extra
// identifiers per sheet. Cloud entries keep their unmodified IDs.
static unsigned clip_at(const gallery_list_t *list,unsigned index)
{
    if (index<list->local) return RECORDING_BASE+list->local-index;
    return list->ids[index-list->local];
}

unsigned gallery_voice_item(gallery_t *g,unsigned current,int delta)
{
    if (!port_messages() && current<RECORDING_BASE) return port_item(LISTEN,current,delta);
    gallery_list_t *list=g->page.list==g->lists ? &g->lists[1] : &g->lists[0];
    g->spare_valid=false;
    read_list(list,LISTEN);
    if (!list->count) return 0;
    int local=toy_recording_index(current,list->local);
    if (local<0 && current>=RECORDING_BASE) return 0;
    unsigned i=local>=0 ? (unsigned)local : list->local;
    while (i<list->count && clip_at(list,i)!=current) i++;
    if (i==list->count) return clip_at(list,0);
    unsigned step=delta>0 ? 1 : list->count-1;
    return clip_at(list,(i+step)%list->count);
}

static int inset(int y,int height,int radius)
{
    int row=y<height/2 ? y : height-1-y;
    if (row>=radius) return 0;
    int dy=radius-row-1, dx=0;
    while (dx*dx+dy*dy<radius*radius) dx++;
    return radius-dx;
}

static unsigned audio_hit(const gallery_sheet_t *s,int x,int y,bool changed)
{
    if (y<ROW_Y) return 0;
    unsigned cell=(unsigned)(y-ROW_Y)/ROW_PITCH;
    int dy=(y-ROW_Y)%ROW_PITCH;
    if (cell>=GALLERY_SIZE || dy>=ROW_H || s->first+cell>=s->list->count) return 0;
    int edge=inset(dy,ROW_H,ROW_RADIUS);
    if (x<ROW_X+edge || x>=ROW_X+ROW_W-edge) return 0;
    unsigned index=s->first+cell;
    unsigned clip=clip_at(s->list,index);
    if (!changed || index<s->list->local) return clip;

    // A cache update can change the revision during a tap. Validate the
    // selected row against the current in-memory directory before acting.
    unsigned ids[GALLERY_LIMIT];
    unsigned n=port_items(s->list->kind,ids,GALLERY_LIMIT);
    unsigned at=index-s->list->local;
    return at<n && ids[at]==clip ? clip : 0;
}

unsigned gallery_hit(const gallery_t *g,int x,int y)
{
    const gallery_sheet_t *s=&g->page;
    if (g->direction || !s->list || !toy_on_panel(x,y)) return 0;
    if (s->list->local!=local_count(s->list->kind)) return 0;
    bool changed=g->revision!=port_gallery_revision();
    if (audio(s->list->kind)) return audio_hit(s,x,y,changed);
    if (changed) return 0;
    for (unsigned i=0;i<GALLERY_SIZE && s->first+i<s->list->count;i++) {
        int dx=x-card_x(i), dy=y-card_y(i);
        if (dx>=-RIM && dx<CARD+RIM && dy>=-RIM && dy<CARD+RIM) return clip_at(s->list,s->first+i);
    }
    return 0;
}

static void fill(uint16_t *dst,int count,uint16_t color)
{
    for (int i=0;i<count;i++) dst[i]=color;
}

static void box(uint16_t *pixels,int x,int y,int w,int h,int radius,uint16_t color)
{
    for (int row=0;row<h;row++) {
        int edge=inset(row,h,radius);
        fill(pixels+(y+row)*WIDTH+x+edge,w-2*edge,color);
    }
}

void gallery_mark(const gallery_t *g,uint16_t *pixels,unsigned clip,bool pressed)
{
    const gallery_sheet_t *s=&g->page;
    unsigned i=0;
    while (i<GALLERY_SIZE && s->first+i<s->list->count && clip_at(s->list,s->first+i)!=clip) i++;
    if (i==GALLERY_SIZE || s->first+i>=s->list->count) return;
    const uint16_t rim=pressed ? GOLD : BACKGROUND;
    bool row_card=audio(s->list->kind);
    int x=(row_card ? ROW_X : card_x(i))-RIM, y=(row_card ? ROW_Y+(int)i*ROW_PITCH : card_y(i))-RIM;
    int h=row_card ? ROW_H : CARD,w=(row_card ? ROW_W : CARD)+2*RIM;
    int radius=row_card ? ROW_RADIUS : CORNER;
    int outer=h+2*RIM;
    for (int row=0;row<outer;row++) {
        int edge=inset(row,outer,radius+RIM);
        uint16_t *dst=pixels+(y+row)*WIDTH+x;
        if (row<RIM || row>=h+RIM) {
            fill(dst+edge,w-2*edge,rim);
        } else {
            int inside=inset(row-RIM,h,radius)+RIM;
            fill(dst+edge,inside-edge,rim);
            fill(dst+w-inside,inside-edge,rim);
        }
    }
}

static unsigned index_of(action_t kind)
{
    for (unsigned i=0;i<KIND_COUNT;i++) if (kinds[i]==kind) return i;
    return 0;
}

// Four small segments share a single 4 px track. The bright portion of the
// current segment tracks vertical position without consuming another row.
static void indicator(const gallery_sheet_t *s,uint16_t *pixels)
{
    enum { BAR=36, SPACE=5, START=(WIDTH-KIND_COUNT*(BAR+SPACE)+SPACE)/2 };
    unsigned active=index_of(s->list->kind);
    unsigned pages=(s->list->count+GALLERY_SIZE-1)/GALLERY_SIZE;
    int x=START+(int)active*(BAR+SPACE);
    for (int i=0;i<KIND_COUNT;i++)
        box(pixels,START+i*(BAR+SPACE),5,BAR,4,2,i==(int)active ? 0x8d39 : MUTED);
    int w=pages>1 ? BAR/(int)pages : BAR;
    if (w<6) w=6;
    if (pages>1) x+=(int)(s->first/GALLERY_SIZE)*(BAR-w)/(int)(pages-1);
    box(pixels,x,5,w,4,2,WHITE);
}

static void draw_card(uint16_t *pixels,unsigned cell,const uint16_t *thumb)
{
    int x=card_x(cell), y=card_y(cell);
    if (!thumb) {
        const uint16_t colors[GALLERY_SIZE]={0x3392,0x8bce,0x3411,0x62ec};
        box(pixels,x,y,CARD,CARD,CORNER,colors[cell]);
        for (int i=-1;i<=1;i++)
            box(pixels,x+CARD/2+20*i-5,y+CARD/2-5,10,10,5,WHITE);
        return;
    }
    for (int row=0;row<CARD;row++) {
        int edge=inset(row,CARD,CORNER);
        memcpy(pixels+(y+row)*WIDTH+x+edge,thumb+row*CARD+edge,(CARD-2*edge)*sizeof(*pixels));
    }
}

static bool populate(gallery_sheet_t *s,uint16_t *pixels,bool init)
{
    unsigned before=s->loaded;
    bool changed=false;
    for (unsigned i=0;i<GALLERY_SIZE && s->first+i<s->list->count;i++) {
        unsigned clip=clip_at(s->list,s->first+i);
        if (audio(s->list->kind)) {
            changed|=audio_row(&s->rows[i],s->player,i,clip,s->list->kind==LISTEN,pixels,init);
            s->loaded|=1u<<i;
            continue;
        }
        if (s->loaded & (1u<<i)) continue;
        const uint16_t *thumb=port_thumbnail(clip);
        if (thumb || init) draw_card(pixels,i,thumb);
        if (thumb) s->loaded|=1u<<i;
    }
    return changed || s->loaded!=before;
}

static void draw_page(gallery_sheet_t *s,uint16_t *pixels)
{
    fill(pixels,WIDTH*HEIGHT,BACKGROUND);
    indicator(s,pixels);
    s->loaded=0;
    if (!s->list->count) {
        const char *const empty[]={"还没有视频","还没有音乐","还没有照片","还没有留言"};
        lab_story(pixels);
        caption_label(s->player->font,pixels,180,43,120,24,empty[index_of(s->list->kind)],
                      WHITE,0x6314,LABEL_BOLD);
        caption_label(s->player->font,pixels,194,418,144,24,"陪小熊玩",0x1149,WHITE,LABEL_BOLD);
        indicator(s,pixels);
        return;
    }
    populate(s,pixels,true);
}

// Only request adjacent pages after the four visible cells.
static void preload(const gallery_sheet_t *s)
{
    if (audio(s->list->kind)) return;
    unsigned first=s->first;
    for (unsigned i=first+GALLERY_SIZE;i<s->list->count && i<first+2*GALLERY_SIZE;i++)
        if (i>=s->list->local) port_preload(clip_at(s->list,i));
    if (first)
        for (unsigned i=first-GALLERY_SIZE;i<first;i++) if (i>=s->list->local) port_preload(clip_at(s->list,i));
}

static bool snapshot(gallery_t *g,uint16_t *pixels,unsigned revision,bool entering)
{
    g->revision=revision;
    g->spare_valid=false;
    gallery_list_t *list=g->page.list;
    bool was_empty=!list->count;
    read_list(list,list->kind);
    if (!entering && was_empty && !list->count) return false;
    if (g->page.first>=list->count)
        g->page.first=list->count ? (list->count-1)/GALLERY_SIZE*GALLERY_SIZE : 0;
    draw_page(&g->page,pixels);
    preload(&g->page);
    return true;
}

static unsigned locate(const gallery_list_t *list,unsigned clip,unsigned fallback)
{
    if (clip) {
        for (unsigned i=0;i<list->count;i++)
            if (clip_at(list,i)==clip) return i/GALLERY_SIZE*GALLERY_SIZE;
    }
    return fallback;
}

static unsigned focus_clip(const audio_player_t *p,action_t kind)
{
    if (kind==MUSIC) return p->song ? p->clip : p->music.focus;
    return kind==LISTEN && !p->song ? p->clip : 0;
}

void gallery_open(gallery_t *g,action_t kind,uint16_t *pixels,unsigned now,bool restore)
{
    unsigned first=restore && g->page.list && g->page.list->kind==kind ? g->page.first : 0;
    g->page=(gallery_sheet_t){.list=&g->lists[0],.rows=g->rows[0],.player=&g->player};
    g->page.list->kind=kind;
    g->refreshed=now;
    g->direction=g->offset=0;
    g->duration=0;
    g->revision=port_gallery_revision();
    g->spare_valid=false;
    read_list(g->page.list,kind);
    if (first>=g->page.list->count) first=0;
    g->page.first=audio(kind) ? locate(g->page.list,focus_clip(&g->player,kind),first) : first;
    draw_page(&g->page,pixels);
    preload(&g->page);
}

bool gallery_player(gallery_t *g,toy_t s,uint16_t *pixels,bool focus)
{
    g->player.clip=toy_audio(s) ? s.clip : 0;
    g->player.token=s.token;
    g->player.start_ms=s.start_ms;
    g->player.song=toy_audio(s) && s.screen==SONG;
    g->player.paused=s.paused;
    g->player.ended=s.ended;
    if (toy_page(s)!=GALLERY || !g->page.list || !audio(g->page.list->kind) || g->direction)
        return false;
    unsigned first=focus ? locate(g->page.list,s.clip,g->page.first) : g->page.first;
    if (first==g->page.first) return populate(&g->page,pixels,false);
    g->page.first=first;
    draw_page(&g->page,pixels);
    g->spare_valid=false;
    return true;
}

bool gallery_refresh(gallery_t *g,uint16_t *pixels,unsigned now)
{
    unsigned cells=g->page.list->count-g->page.first;
    if (cells>GALLERY_SIZE) cells=GALLERY_SIZE;
    unsigned period=g->page.loaded==(1u<<cells)-1 ? RETRY_MS : TILE_MS;
    if (audio(g->page.list->kind)) period=g->player.clip ? 100 : 350;
    if (now-g->refreshed<period) return false;
    g->refreshed=now;
    unsigned revision=port_gallery_revision();
    if (cells && revision==g->revision && g->page.list->local==local_count(g->page.list->kind))
        return populate(&g->page,pixels,false);
    return snapshot(g,pixels,revision,false);
}

static int direction_for(const gallery_t *g,int delta,bool horizontal)
{
    if (delta<0 && (horizontal || g->page.first+GALLERY_SIZE<g->page.list->count)) return 1;
    if (delta>0 && (horizontal || g->page.first)) return -1;
    return 0;
}

static void prepare(gallery_t *g,uint16_t *pixels,int direction,bool horizontal)
{
    gallery_list_t *list=g->page.list;
    unsigned first=0;
    action_t kind=list->kind;
    if (horizontal) {
        kind=kinds[(index_of(kind)+KIND_COUNT+direction)%KIND_COUNT];
        list=list==&g->lists[0] ? &g->lists[1] : &g->lists[0];
    } else first=direction>0 ? g->page.first+GALLERY_SIZE : g->page.first-GALLERY_SIZE;
    if (g->spare_valid && g->incoming.list->kind==kind && g->incoming.first==first &&
        g->incoming.list->local==local_count(kind)) {
        populate(&g->incoming,pixels,false);
        return;
    }
    if (horizontal) {
        read_list(list,kind);
        if (kind==MUSIC) first=locate(list,focus_clip(&g->player,kind),0);
    }
    g->incoming=(gallery_sheet_t){.first=first,.list=list,.player=&g->player,
        .rows=g->page.rows==g->rows[0] ? g->rows[1] : g->rows[0]};
    draw_page(&g->incoming,pixels);
    g->spare_valid=true;
}

bool gallery_drag(gallery_t *g,uint16_t *pixels,uint16_t *spare,int delta,
                  bool horizontal,bool pressed,unsigned now)
{
    if (g->duration) return false;
    int direction=g->revision==port_gallery_revision() ? direction_for(g,delta,horizontal) : 0;
    if (!direction) {
        bool moved=g->direction!=0;
        g->direction=g->offset=0;
        return moved;
    }
    int distance=delta<0 ? -delta : delta;
    if (!spare) {
        if (pressed || distance<DRAG_THRESHOLD) return false;
        prepare(g,pixels,direction,horizontal);
        g->page=g->incoming;
        g->spare_valid=false;
        preload(&g->page);
        return true;
    }
    if (g->direction!=direction || g->horizontal!=horizontal) {
        g->direction=direction;
        g->horizontal=horizontal;
        prepare(g,spare,direction,horizontal);
    }
    int extent=horizontal ? WIDTH : GALLERY_HEIGHT;
    if (distance>extent) distance=extent;
    int offset=direction*distance;
    if (offset==g->offset && pressed) return false;
    g->offset=offset;
    if (pressed) return true;
    g->started=now;
    g->origin=offset;
    g->commit=distance>=DRAG_THRESHOLD;
    int remaining=g->commit ? extent-distance : distance;
    g->duration=SETTLE_BASE_MS+SETTLE_EXTRA_MS*remaining/extent;
    return true;
}

// Swap ownership on commit. Aborted gestures never invalidate the old sheet.
bool gallery_step(gallery_t *g,uint16_t **pixels,uint16_t **spare,unsigned now)
{
    if (!g->duration) return false;
    unsigned age=now-g->started;
    if (age<g->duration) {
        int remaining=(int)(g->duration-age);
        int extent=g->horizontal ? WIDTH : GALLERY_HEIGHT;
        int target=g->commit ? g->direction*extent : 0;
        int offset=target+(g->origin-target)*remaining*remaining/(int)(g->duration*g->duration);
        if (offset==g->offset) return false;
        g->offset=offset;
        return true;
    }
    if (g->commit) {
        uint16_t *old=*pixels;
        *pixels=*spare;
        *spare=old;
        gallery_sheet_t previous=g->page;
        g->page=g->incoming;
        g->incoming=previous;
        if (g->revision==port_gallery_revision()) {
            populate(&g->page,*pixels,false);
            preload(&g->page);
        }
    }
    g->direction=g->offset=0;
    g->duration=0;
    return true;
}

static void gallery_horizontal(const esp_gsp_canvas_surface_t *r,const gallery_t *g,const uint16_t *pixels,const uint16_t *spare)
{
    // A clipped tile can straddle the seam. Each line needs at most two copies.
    int offset=g->offset;
    for (int row=0;row<r->height;row++) {
        int y=r->y+row;
        int x=r->x+(y<GALLERY_TOP ? 0 : offset);
        uint16_t *dst=(uint16_t *)((uint8_t *)r->pixels+row*r->stride_bytes);
        int width=r->width;
        while (width>0) {
            const uint16_t *src=(x<0 || x>=WIDTH) ? spare : pixels;
            int column=x<0 ? x+WIDTH : x>=WIDTH ? x-WIDTH : x;
            int count=width<WIDTH-column ? width : WIDTH-column;
            memcpy(dst,src+y*WIDTH+column,count*sizeof(*dst));
            dst+=count;
            x+=count;
            width-=count;
        }
    }
}

void gallery_draw(const esp_gsp_canvas_surface_t *r,const gallery_t *g,const uint16_t *pixels,const uint16_t *spare)
{
    if (g->horizontal) { gallery_horizontal(r,g,pixels,spare); return; }
    // At most three contiguous runs: fixed header, outgoing and incoming
    // sheets. Keep the clipped tile path for narrow GSP updates.
    for (int row=0;row<r->height;) {
        int y=r->y+row;
        const uint16_t *src=pixels;
        int rows=GALLERY_TOP-y;
        if (y>=GALLERY_TOP) {
            y+=g->offset;
            if (y<GALLERY_TOP || y>=HEIGHT) {
                src=spare;
                y-=g->direction*GALLERY_HEIGHT;
            }
            rows=HEIGHT-y;
        }
        if (rows>r->height-row) rows=r->height-row;
        uint8_t *dst=(uint8_t *)r->pixels+row*r->stride_bytes;
        src+=y*WIDTH+r->x;
        if (r->width==WIDTH && r->stride_bytes==WIDTH*sizeof(*src)) {
            memcpy(dst,src,rows*r->stride_bytes);
        } else {
            for (int i=0;i<rows;i++)
                memcpy(dst+i*r->stride_bytes,src+i*WIDTH,r->width*sizeof(*src));
        }
        row+=rows;
    }
}

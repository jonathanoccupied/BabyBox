// SPDX-License-Identifier: Apache-2.0
#include "caption.h"
#include "port.h"
#include <string.h>

enum { SIDE=24, HEADER=8, STRIDE=2+SIDE*SIDE/4, MAX_GLYPHS=8192, POLL_MS=40,
       BODY=CAPTION_COLUMNS-3, GAP=6, PAD=12, RADIUS=18, BOTTOM=454,
       DARK=0x10c5, WHITE=0xffff, MINT=0x873a, PEACH=0xfdd0, SUBSTITUTE=0x25a1 };

static unsigned little16(const uint8_t *p)
{
    return p[0] | ((unsigned)p[1]<<8);
}

void caption_init(caption_t *c)
{
    size_t size=0;
    const uint8_t *data=port_caption_font(&size);
    if (!data || size<HEADER || memcmp(data,"BX24",4)) return;
    unsigned count=little16(data+4) | (little16(data+6)<<16);
    if (!count || count>MAX_GLYPHS || count>(size-HEADER)/STRIDE) return;
    c->font=data+HEADER;
    c->count=count;
}

static const uint8_t *lookup(const caption_t *c,unsigned code)
{
    unsigned start=0,end=c->count;
    while (start<end) {
        unsigned mid=start+(end-start)/2;
        const uint8_t *entry=c->font+mid*STRIDE;
        unsigned key=little16(entry);
        if (code==key) return entry+2;
        if (code>key) start=mid+1;
        else end=mid;
    }
    return NULL;
}

// Consume a complete Unicode scalar, replacing malformed or unsupported input
// once. Do not walk past a partial final sequence during streaming updates.
static unsigned decode(const unsigned char **text)
{
    unsigned head=*(*text)++;
    if (head<0x80) return head;
    if (head<0xc2 || head>0xf4) return SUBSTITUTE;
    unsigned extra=head<0xe0 ? 1 : head<0xf0 ? 2 : 3;
    unsigned code=head & (0x3fu>>extra);
    for (unsigned i=0;i<extra;i++) {
        if ((**text & 0xc0)!=0x80) return SUBSTITUTE;
        code=(code<<6) | (*(*text)++ & 0x3fu);
    }
    if (extra==3 || (extra==2 && code<0x800) || (code>=0xd800 && code<=0xdfff))
        return SUBSTITUTE;
    return code;
}

static const char *prompt_text(const char *key)
{
    // These are the bundled recordings in tools/studio/prompts.py.
    static const struct { const char *key,*text; } cues[]={
        {"bear","我在呀，想跟我说什么呀？"},
        {"empty","我没听清呢，点一下麦克风，再试试吧。"},
        {"missing","哎呀，没放出来。换一个试试吧。"},
        {"nomatch","我没找到，换一个好不好？"},
        {"clarify","有好几个呢，再跟我说说，是哪一个呀？"},
        {"storage","没能存下来。请大人来帮忙吧。"},
    };
    for (unsigned i=0;i<sizeof cues/sizeof *cues;i++)
        if (!strcmp(key,cues[i].key)) return cues[i].text;
    return "";
}

static void layout(caption_t *c,const char *text)
{
    // Keep only two trailing lines. Resolve glyphs once per changed caption
    // instead of searching flash again for every scanline or animation frame.
    unsigned codes[CAPTION_LINES][BODY]={0};
    unsigned used[CAPTION_LINES]={0},line=0;
    const unsigned char *p=(const unsigned char *)text;
    bool newline=false;
    while (*p) {
        unsigned code=decode(&p);
        if (code=='\n') newline=used[line]!=0;
        if (code<32) continue;
        if (newline || used[line]==BODY) {
            newline=false;
            line=1-line;
            used[line]=0;
        }
        used[line]++;
        codes[line][used[line]-1]=code;
    }
    c->lines=!!used[0]+!!used[1];
    const uint8_t *unknown=lookup(c,SUBSTITUTE);
    for (unsigned row=0;row<c->lines;row++) {
        caption_line_t *out=&c->rows[row];
        out->used=0;
        if (!row) {
            const unsigned char *prefix=(const unsigned char *)(c->child ? "你：" : "小特：");
            while (*prefix) out->glyph[out->used++]=lookup(c,decode(&prefix));
        }
        unsigned src=row==c->lines-1 ? line : 1-line;
        for (unsigned i=0;i<used[src];i++) {
            const uint8_t *glyph=lookup(c,codes[src][i]);
            out->glyph[out->used++]=glyph ? glyph : unknown;
        }
    }
}

bool caption_update(caption_t *c,toy_t state,unsigned now)
{
    if (!c->font) return false;
    bool was_visible=c->lines!=0;
    if (toy_page(state)!=ASK) {
        if (c->active) {
            c->active=false;
            c->lines=0;
            memset(c->text,0,sizeof c->text);
        }
        return was_visible;
    }
    bool child=state.mic==COMMAND;
    bool changed=!c->active || c->token!=state.token || c->child!=child || c->prompt!=state.prompt;
    if (!changed && (state.prompt || now-c->sampled<POLL_MS)) return false;
    c->sampled=now;
    unsigned revision=state.prompt ? 0 : port_caption(c->text,sizeof c->text);
    if (!changed && revision==c->revision) return false;
    // Playback and ASR publish on different tasks. Never assign the previous
    // speaker's last snapshot to the next speaker during a handoff.
    if (c->active && !state.prompt && !c->prompt && c->child!=child && revision==c->revision)
        c->text[0]=0;
    c->text[sizeof c->text-1]=0;
    c->revision=revision;
    c->token=state.token;
    c->prompt=state.prompt;
    c->active=true;
    c->child=child;
    layout(c,state.prompt ? prompt_text(state.prompt) : c->text);
    return was_visible || c->lines;
}

static int corner_inset(int distance)
{
    if (distance>=RADIUS) return 0;
    int dy=RADIUS-1-distance,dx=0;
    while (dx*dx+dy*dy<RADIUS*RADIUS) dx++;
    return RADIUS-dx;
}

static void lettering(const caption_t *c,const caption_line_t *line,uint16_t *dst,
                      int left,int right,int row)
{
    int x=WIDTH/2-(int)line->used*SIDE/2;
    unsigned prefix=line==c->rows ? (c->child ? 2 : 3) : 0;
    const uint16_t tones[]={DARK,0x630e,0xb596,WHITE};
    for (unsigned i=0;i<line->used;i++,x+=SIDE) {
        if (!line->glyph[i] || x+SIDE<=left || x>=right) continue;
        const uint8_t *bits=line->glyph[i]+row*(SIDE/4);
        int start=x<left ? left-x : 0, stop=x+SIDE>right ? right-x : SIDE;
        for (int n=start;n<stop;n++) {
            unsigned alpha=(bits[n/4]>>(2*(n%4)))&3;
            dst[x+n-left]=i<prefix && alpha==3 ? (c->child ? MINT : PEACH) : tones[alpha];
        }
    }
}

void caption_draw(const caption_t *c,const esp_gsp_canvas_surface_t *r)
{
    if (!c->lines || r->y>=BOTTOM) return;
    int h=2*PAD+(int)c->lines*(SIDE+GAP)-GAP,top=BOTTOM-h;
    if (r->y+r->height<=top) return;
    unsigned widest=c->rows[0].used;
    if (c->lines==2 && c->rows[1].used>widest) widest=c->rows[1].used;
    int x0=(WIDTH-(int)widest*SIDE)/2-PAD;
    int right=r->x+r->width;
    for (int y=r->y<top ? top : r->y;y<BOTTOM && y<r->y+r->height;y++) {
        int dy=y-top;
        int x=x0+corner_inset(dy<h/2 ? dy : h-1-dy);
        int start=x<r->x ? r->x : x, end=WIDTH-x>right ? right : WIDTH-x;
        if (start>=end) continue;
        uint16_t *dst=(uint16_t *)((uint8_t *)r->pixels+(y-r->y)*r->stride_bytes);
        for (int i=start;i<end;i++) dst[i-r->x]=DARK;
        if (dy<PAD || dy>=h-PAD) continue;
        int row=(dy-PAD)%(SIDE+GAP);
        if (row<SIDE) lettering(c,&c->rows[(dy-PAD)/(SIDE+GAP)],dst,r->x,right,row);
    }
}

static uint16_t mix565(uint16_t bg,uint16_t fg,unsigned alpha)
{
    unsigned rb=((bg&0xf81f)*(4-alpha)+(fg&0xf81f)*alpha)>>2;
    unsigned green=((bg&0x7e0)*(4-alpha)+(fg&0x7e0)*alpha)>>2;
    return (uint16_t)((rb&0xf81f)|(green&0x7e0));
}

static int advance_for(unsigned code,int size,label_style_t style)
{
    if (code>=128) return size;
    if (style==LABEL_TIME) return code==':' ? TIME_COLON : TIME_DIGIT;
    return size*2/3;
}

int caption_label(const caption_t *font,uint16_t *pixels,int x,int y,int width,int size,
                  const char *text,uint16_t color,uint16_t background,label_style_t style)
{
    if (!font || !font->font || x<0 || y<0 || width<1 || x+width>WIDTH || size<1 ||
        size>SIDE || (style==LABEL_TIME && size!=SIDE) || y+size>HEIGHT) return 0;
    const uint16_t tones[]={background,mix565(background,color,1),mix565(background,color,3),color};
    const unsigned char *p=(const unsigned char *)text;
    int start=x, end=x+width;
    while (*p) {
        unsigned code=decode(&p);
        if (code<32) continue;
        int advance=advance_for(code,size,style);
        if (x+advance>end) break;
        if (*p && x+advance+advance_for(*p,size,style)>end) {
            code=0x2026;
            if (x+size>end) x=end-size;
            if (x<start) break;
            advance=size;
        }
        const uint8_t *bits=lookup(font,code);
        if (!bits) bits=lookup(font,SUBSTITUTE);
        if (!bits) continue;
        for (int row=0;row<size;row++) {
            const uint8_t *src=bits+(row*SIDE/size)*(SIDE/4);
            uint16_t *dst=pixels+(y+row)*WIDTH+x;
            unsigned previous=0;
            for (int col=0;col<advance;col++) {
                int pos=(col+(size-advance)/2)*SIDE/size;
                unsigned alpha=(src[pos/4]>>(2*(pos%4)))&3;
                // Expand strokes inside this glyph only. No extra flash atlas,
                // overlapping next glyph or blurring the separate dialogue UI.
                unsigned coverage=alpha;
                if (style==LABEL_BOLD) {
                    if (previous>coverage) coverage=previous;
                    if (row>0) {
                        const uint8_t *above=src-SIDE/4;
                        unsigned top=(above[pos/4]>>(2*(pos%4)))&3;
                        if (top>coverage+1) coverage=top-1;
                    }
                }
                previous=alpha;
                if (coverage) dst[col]=tones[coverage];
            }
        }
        x+=advance;
    }
    return x-start;
}

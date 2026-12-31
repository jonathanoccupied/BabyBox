#include "reading/drawing.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static unsigned records, helped, spoken;
static bool fail_save, previewed, review;
static uint8_t data[400000];
static uint16_t pixels[480*480];
static lesson_t game;

size_t learning_deck(void *dst,size_t capacity,unsigned *rev)
{
    if (review) {
        assert(capacity>game.starter_size);
        memcpy(dst,game.starter,game.starter_size);
        ((uint8_t *)dst)[8+15]=1;
        *rev=5;
        return game.starter_size;
    }
    return 0;
}

bool learning_result(const char *term,bool hint,bool preview)
{
    assert(*term && strlen(term)<=12);
    if (fail_save) return false;
    previewed=preview;
    ++records;
    helped+=hint;
    return true;
}

bool port_read_aloud(const reading_cue_t *cue)
{
    assert(cue->count && cue->count<=5);
    int16_t *out=NULL;
    size_t samples=reading_pcm(cue,&out);
    assert(out && samples>1000);
    unsigned loud=0;
    for (size_t i=0;i<samples;i++) loud+=(abs(out[i])>150);
    assert(loud>300);
    free(out);
    spoken++;
    return true;
}

const uint8_t *port_course(size_t *length)
{
    FILE *f=fopen("media/reading.bin","rb");
    assert(f);
    *length=fread(data,1,sizeof data,f);
    assert(!ferror(f) && feof(f) && !fclose(f));
    return data;
}

static bool missing_extra;
const uint8_t *port_explore(size_t *length)
{
    static uint8_t deck[DECK_BYTES];
    if (missing_extra) { *length=0; return NULL; }
    FILE *f=fopen("media/explore.bin","rb");
    assert(f);
    *length=fread(deck,1,sizeof deck,f);
    assert(!ferror(f) && feof(f) && !fclose(f));
    return deck;
}

static void extra_rounds(void)
{
    lesson_t test={0};
    const char *words[]={"鱼","兔","日","大","星","草","叶","鱼"};
    for (unsigned i=0;i<8;i++) {
        assert(lesson_start(&test,i*1000));
        assert(!strcmp(lesson_card(&test)->word,words[i]));
        assert(test.count==(i>=3 && i<7 ? 12u : 9u));
        test.phase=COLLECT;
        test.index=ROUND_SIZE-1;
    }
    missing_extra=true;
    test.offset=6;
    assert(lesson_start(&test,9000));
    assert(!strcmp(lesson_card(&test)->word,"鱼"));
    missing_extra=false;
    lesson_dispose(&test);
}

static void check_picture_cards(void)
{
    FILE *f=fopen("tools/studio/lesson_assets/course.tsv","r");
    assert(f);
    char row[256];
    unsigned count=0;
    while (fgets(row,sizeof row,f)) {
        char *word=strtok(row,"\t"),*stage=strtok(NULL,"\t");
        assert(word && stage);
        if (strcmp(stage,"看图启蒙") || strlen(word)!=3) continue;
        assert(picture(pixels,word,240,177));
        ++count;
    }
    assert(count==49 && !ferror(f) && !fclose(f));
    assert(picture(pixels,"小兔",240,177));
    assert(picture(pixels,"小猫",240,177));
    assert(picture(pixels,"苹果",240,177));
    assert(picture(pixels,"太阳",240,177));
    assert(picture(pixels,"月亮",240,177));
    assert(!picture(pixels,"热胀冷缩",240,177));
}

static void check_joins(void)
{
    uint8_t clip[1600];
    memset(clip,0x91,sizeof clip);
    reading_cue_t cue={.count=2,.parts={{clip,sizeof clip},{clip,sizeof clip}}};
    int16_t *out=NULL;
    size_t n=reading_pcm(&cue,&out);
    assert(n==2*(sizeof clip*2+800));
    assert(out[0]==0 && out[n-1]==0 && out[200]>500);
    for (int i=3200;i<4800;i++) assert(!out[i]);
    free(out);
    cue.parts[0].len=0;
    assert(!reading_pcm(&cue,&out) && !out);
}

int main(void)
{
    check_joins();
    check_picture_cards();
    size_t n=0;
    const uint8_t *src=port_course(&n);
    assert(!lesson_open(&game,src,n-1));
    assert(!lesson_open(&game,src,7));
    assert(lesson_open(&game,src,n));
    assert(!lesson_pack(&game,src,9));
    assert(lesson_start(&game,1000));
    assert(game.phase==LEARN && !strcmp(lesson_card(&game)->word,"鱼"));
    assert(spoken==1 && !records);
    assert(!lesson_tap(&game,20,200,1001));
    unsigned now=1100;
    for (int i=0;i<12;i++) {
        if (game.phase==COLLECT) assert(lesson_tap(&game,409,410,now));
        assert(game.phase==LEARN);
        lesson_draw(&game,pixels,now);
        assert(lesson_tap(&game,420,60,now+5));
        assert(lesson_tap(&game,411,409,now+250));
        assert(game.phase==CHOOSE);
        assert(!lesson_tap(&game,411,409,now+470)); // double-tap on the arrow
        lesson_draw(&game,pixels,now+250);
        int x=game.right ? 350 : 130;
        if (!(i%2)) {
            assert(lesson_tap(&game,480-x,370,now+820));
            assert(game.hint && records==(unsigned)i);
            assert(!lesson_tap(&game,480-x,370,now+1000));
            lesson_draw(&game,pixels,now+1100);
        }
        assert(lesson_tap(&game,x,370,now+1300));
        assert(game.phase==REWARD && records==(unsigned)i+1);
        assert(!lesson_tap(&game,x,370,now+1400));
        lesson_draw(&game,pixels,now+1400);
        assert(lesson_step(&game,now+2300));
        lesson_draw(&game,pixels,now+2300);
        assert(lesson_step(&game,now+12700));
        lesson_draw(&game,pixels,now+12700);
        assert(lesson_tap(&game,409,410,now+13000));
        assert(game.phase==((i%3==2)?COLLECT:LEARN));
        lesson_draw(&game,pixels,now+13000);
        now+=14000;
    }
    assert(records==12 && helped==6);
    assert(lesson_tap(&game,80,218,now));
    assert(previewed);
    review=true;
    assert(lesson_start(&game,now+1));
    assert(game.phase==CHOOSE);
    int wrong=game.right ? 130 : 350;
    assert(lesson_tap(&game,wrong,365,now+701));
    assert(lesson_start(&game,now+780)); // leave and reopen the same missed card
    assert(game.hint && game.phase==CHOOSE);
    assert(lesson_tap(&game,game.right?350:130,365,now+1550));
    assert(!previewed && helped==7 && records==13);
    assert(lesson_step(&game,now+15100));
    assert(lesson_tap(&game,230,245,now+15700));
    assert(game.phase==WRITE);
    assert(lesson_step(&game,now+26300));
    assert(records==13);
    lesson_dispose(&game);
    review=false;
    extra_rounds();
    puts("Reading: lesson, replay, retry, stroke playback, 4 rounds and offline rollover OK");
}

const uint8_t *port_pictures(size_t *size)
{
    static uint8_t atlas[256000];
    FILE *f=fopen("components/app_hello/reading/pictures.bin","rb");
    assert(f);
    *size=fread(atlas,1,sizeof atlas,f);
    assert(!ferror(f) && feof(f) && !fclose(f));
    return atlas;
}

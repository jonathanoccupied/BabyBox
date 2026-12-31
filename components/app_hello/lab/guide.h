// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../captions/caption.h"
#include "levels.h"
#include "family.h"
#include "art.h"
#include <stdio.h>
#include <string.h>

// Three experiments per row. The second line gives an adult something
// concrete to explore together, even after the child has solved the puzzle.
typedef struct { const char *title,*action,*observation; } discovery_t;
static const discovery_t discoveries[]={
    {"滚下山坡","把小球举高再放手","从高处滚下来能冲得更远"},
    {"小球回家","拿到星星再进洞","倾斜时小球会向低处滚"},
    {"转弯寻宝","绕过墙去找星星","转弯前试着慢下来"},
    {"迷宫探险","收齐星星再进洞","碰墙也能沿着墙边走"},
    {"抛球入靶","拖出弧线再松手","小球飞起来还会落下来"},
    {"越过高墙","试着让弧线越过墙","太平会撞墙，太高又会飞过头"},
    {"风中投球","看风向打中每个靶","顶着风要多用一点力"},
    {"冰上滑行","滑到墙边再转向","冰面很滑，要靠墙停住"},
    {"绕冰岛","收齐星星停进洞里","看看哪面墙能帮你停下"},
    {"冰川寻宝","想好停靠点再出发","从终点往回看也能找到路"},

    {"沉沉浮浮","把东西放进水里","同样大小的东西有的浮有的沉"},
    {"装船出发","装卸货物对齐虚线","装得越重，船沉得越深"},
    {"两条小船","把箱子分给两条船","挪走货物，船身就会升高"},
    {"宽船窄船","让两船对齐各自的线","同样重的箱子让窄船下沉更多"},
    {"小小水闸","开闸让水到虚线","水从高的一边流向低的一边"},
    {"接力送水","轮流打开两道闸","中间的池子可以帮忙送水"},
    {"宽窄水池","看水位分水给两边","同样多的水在窄池里升得更高"},
    {"小鸭靠岸","带小鸭摘星再靠岸","松开手还会向前漂一小段"},
    {"急流礁石","绕过石头去摘星","提前转弯就更容易避开礁石"},
    {"逆流回家","看水流换一条航线","顺流快，逆流慢"},

    {"跷跷板","移动积木让两边一样高","离中间越远越容易压下去"},
    {"移动支点","拖动底下的橙色支点","把支点往重的那边挪一挪"},
    {"移动砝码","挪一挪有小点的积木","重的靠近中间也能平衡"},
    {"一起平衡","看看哪块可以左右挪","看看哪一边需要多一点力"},
    {"转转齿轮","转动齿轮对准星星","咬在一起的轮子反着转"},
    {"分开再合","点连杆分开齿轮再对星","轮子分开就能单独转"},
    {"齿轮工厂","逐个对星再接回连杆","小轮转得快，大轮转得慢"},
    {"稳稳搭高","移动带把手的积木","让上面的重心落在下面的积木上"},
    {"窄桥平衡","把每一层都放稳","上面越重，下面越要对准它"},
    {"顶上载货","把积木移到货物下面","把另一块放到对面也能帮忙"},

    {"兔子影子","移动小兔试试","越靠近灯，影子越大"},
    {"彩灯开花","点亮灯照出目标颜色","红光和绿光加起来是黄光"},
    {"追影子","拖灯和小兔对齐影子","灯往上走，影子往下走"},
    {"小小镜子","点镜子让光转弯","转动镜子会改变光的方向"},
    {"彩色滤片","点滤片调出目标颜色","滤片会挡住一部分颜色"},
    {"小孔成像","移动小兔对准倒影","光线穿过小孔，图像上下颠倒"},
    {"星光接力","让光穿过所有星星","先找第一面能改变光路的镜子"},
    {"缤纷花园","依次调出花朵的颜色","加一盏灯和加一片滤片有何不同"},
    {"小小日食","只遮住月亮标记的光","月亮挡住阳光，地上就有了影子"},
    {"双色光路","把两道光各自送回家","转动共用的镜子时看看两道光"},

    {"点亮小灯","点开关让所有灯亮起来","电路接成一圈灯才会亮"},
    {"水管工厂","转动管子把水送到水滴","一条管子也可以分成两路"},
    {"小机器人","排好方向再按绿色三角","机器人会按你的顺序一步一步走"},
    {"磁铁小车","按住磁铁把车停到星星下","同色推开，不同色拉近"},
    {"图形规律","看看前面再补上图形","最后一关找一找镜子两边的朋友"}
};

static void label(const caption_t *font,canvas_t p,int x,int y,int size,const char *text,int bg)
{
    int width=(int)strlen(text)/3*size;
    caption_label(font,p,x-width/2,y-size/2,width,size,text,INK,bg,LABEL_BOLD);
}

static void number_label(const caption_t *font,canvas_t p,int x,int y,int n,int bg)
{
    char text[6];
    snprintf(text,sizeof text,"%u",(unsigned)n%100);
    caption_label(font,p,x-(n>=10 ? 16 : 8),y-12,36,24,text,INK,bg,LABEL_BOLD);
}

static void lab_labels(const lab_t *s,const caption_t *font,canvas_t p)
{
    if (s->page==LAB_MENU) {
        label(font,p,168,76,19,"工程师",RGB(0xffdb8b));
        label(font,p,312,76,19,"去探险",RGB(0xa8f2dd));
        return;
    }
    if (s->family.enabled) {
        const family_t *f=&s->family;
        static const char *const goals[][2]={
            {"小熊想听铃","别吵醒小熊"}, {"对准高虚线","对准低虚线"},
            {"右边翘起来","右边沉下去"}, {"大兔进窗","小兔进窗"},
            {"往右送信","往左送信"}
        };
        const char *hint=f->incompatible ? "旧题已保留" : f->save_failed ? "题目未保存" :
                         f->handed ? "轮到你啦" : s->page==LAB_BALL ? "点小熊换目标" : "点这里换目标";
        label(font,p,261,39,24,goals[s->page-1][f->alternate],WHITE);
        label(font,p,261,69,18,hint,WHITE);
        int bg=s->page==LAB_BALL ? RGB(0xffe298) : WHITE;
        label(font,p,82,458,19,"再来",bg);
        label(font,p,398,458,19,"换人玩",bg);
        if (family_replay(s)) label(font,p,286,430,21,"回放",WHITE);
        else label(font,p,263,430,21,"换玩具",WHITE);
        return;
    }
    int first=(s->page-1)*10;
    if (s->picker) {
        const char *const titles[]={"小球乐园","玩水天地","神奇的力","光影舞台","小小工程师"};
        label(font,p,240,52,24,titles[s->page-1],CREAM);
        for (int i=0;i<15;i++) {
            int y=140+72*(i/3),n=1+s->sheet*15+i;
            if (i%3==0) label(font,p,126,y,21,discoveries[first+(n-1)/3].title,CREAM);
            number_label(font,p,239+90*(i%3),y,n,s->completed[s->page]&(1u<<(n-1)) ? SOFT : WHITE);
        }
        return;
    }
    const discovery_t *d=discoveries+first+(s->level-1)/3;
    label(font,p,242,52,22,d->title,WHITE);
    number_label(font,p,331,52,s->level,WHITE);
    if (s->hint) {
        label(font,p,240,204,24,d->action,WHITE);
        label(font,p,240,250,21,d->observation,WHITE);
    }
}

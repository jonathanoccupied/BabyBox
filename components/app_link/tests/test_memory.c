// SPDX-License-Identifier: Apache-2.0
#include "toy_memory.h"
#include "nvs.h"
#include <assert.h>
#include <stdio.h>

enum { GOOD, OPEN_ERROR, READ_ERROR, WRITE_ERROR, COMMIT_ERROR, VERIFY_ERROR };
static unsigned char saved[256], pending[256];
static size_t length, staged;
static int fail, writes, reads, handles;
static char reply[256], hint[128];

int nvs_open(const char *ns, int mode, nvs_handle_t *h)
{
    assert(!strcmp(ns,"toy_memory"));
    if (fail==OPEN_ERROR) return -1;
    if (!length && mode==NVS_READONLY) return ESP_ERR_NVS_NOT_FOUND;
    *h=mode+1;
    handles++;
    return ESP_OK;
}
int nvs_get_blob(nvs_handle_t h, const char *key, void *dst, size_t *size)
{
    assert(h==1 && !strcmp(key,"facts"));
    reads++;
    if (fail==READ_ERROR || *size<length) return -1;
    if (!length) return ESP_ERR_NVS_NOT_FOUND;
    memcpy(dst,saved,length);
    *size=length;
    return ESP_OK;
}
int nvs_set_blob(nvs_handle_t h, const char *key, const void *src, size_t size)
{
    assert(h==2 && !strcmp(key,"facts") && size<sizeof pending);
    if (fail==WRITE_ERROR) return -1;
    staged=size;
    memcpy(pending,src,size);
    return ESP_OK;
}
int nvs_commit(nvs_handle_t h)
{
    assert(h==2 && staged);
    if (fail==COMMIT_ERROR) return -1;
    if (fail!=VERIFY_ERROR) {
        memcpy(saved,pending,staged);
        length=staged;
    }
    staged=0;
    ++writes;
    return ESP_OK;
}
void nvs_close(nvs_handle_t h) { assert(h && handles==1); --handles; }

static bool has(const char *topic)
{
    for (size_t i=0;i+strlen(topic)<=length;i++)
        if (!memcmp(saved+i,topic,strlen(topic))) return true;
    return false;
}
static void ask(const char *text, const char *part)
{
    assert(toy_memory_turn(text,reply,sizeof reply));
    assert(*reply && strstr(reply,part));
    assert(!handles);
}
static void ignore(const char *text)
{
    int before=writes;
    strcpy(reply,"old");
    assert(!toy_memory_turn(text,reply,sizeof reply));
    assert(!*reply && !handles && before==writes);
}
static void setup(void)
{
    ask("我喜欢什么？","还不");
    assert(!writes);
    ask("小特小特，请记住我喜欢磁悬浮。","磁悬浮");
    ask("我最喜欢的颜色是蓝色！","蓝色");
    ask("叫我小米吧。","小米");
    assert(has("小米") && has("磁悬浮") && has("蓝色"));
    assert(!has("我喜欢") && !has("叫我") && !has("小特"));
    assert(writes==3);
}
static void preference_tests(void)
{
    ask("我叫什么？","小米");
    ask("我最喜欢什么颜色","蓝色");
    ask("你好小特，我最喜欢什么颜色？","蓝色");
    ask("我喜欢什么？","磁悬浮");
    ask("我喜欢磁悬浮","磁悬浮");
    assert(!writes && reads);
    toy_memory_context("我想看我喜欢的那个",hint,sizeof hint);
    assert(strstr(hint,"磁悬浮") && !strstr(hint,"小米"));
    toy_memory_context("画一只我最喜欢的颜色的小鸟",hint,sizeof hint);
    assert(strstr(hint,"蓝色") && !strstr(hint,"小米") && !strstr(hint,"磁悬浮"));
    toy_memory_context("天为什么是蓝的",hint,sizeof hint);
    assert(!*hint);
    ask("我的小名叫豆豆","豆豆");
    assert(!has("小米"));
    ask("以后叫我小花","小花");
    ask("我最喜欢的颜色改成黄色","黄色");
    assert(!has("蓝色"));
    ask("小特，小特，我喜欢小熊","小熊");
    ask("我现在喜欢小火车了","小火车");
    assert(!has("磁悬浮"));
    toy_memory_end_turns();
    ask("忘掉这个","哪");
    assert(has("小火车"));
    ask("我还喜欢兔兔","兔兔");
    ask("忘掉这个","忘");
    assert(!has("兔兔") && has("小火车"));
    ask("忘记我的小名","忘");
    assert(!has("小花") && has("黄色"));
    ask("忘记我喜欢小火车","忘");
    assert(!has("小火车") && has("黄色"));
    ask("忘掉我喜欢的颜色","忘");
    assert(!has("黄色"));
    ask("忘掉这个","哪");
}
static void privacy_tests(void)
{
    const char *bad[]={"我喜欢什么动物呢","你喜欢什么","我要看小火车","我想听音乐",
        "我喜欢小猫吗","我不喜欢飞机","我喜欢小车但是我不喜欢大车","我喜欢你给我放歌",
        "我喜欢听妈妈的录音","我喜欢小火车，帮我播放","我喜欢蓝色？","我喜欢真的超级超级大的爱笑小恐龙",
        "我喜欢小特小特","我喜欢暂停播放","我喜欢的是什么故事","我喜欢ABC","我的名字叫小米",
        "爸爸叫我小米","我喜欢\xff","我想看我喜欢的那个","我喜欢播放录音","叫我听歌","叫我小米吗",
        "请问你叫什么名字","我叫小可爱","你可以关闭记忆吗","忘记了吗","小米喜欢花花","我喜欢小猫，我家在上海",
        "你记得刚才讲的故事吗","记住我的密码","给妈妈留言","今天真开心","",NULL};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) ignore(bad[i]);
    const char *private[]={"我家的地址是大街","我住在这里","妈妈的电话号码","我的学校是小公园",
        "我最喜欢的幼儿园叫花园","我的真实姓名是小米","我的生日","一二三四五六七八九",
        "号码是１３８００００００００","我在向阳小学","我叫小明","我的名字叫小亮","我的密码是123456",
        "我最喜欢的数字是123456789","家在哪里","我家在上海","我的小名叫豆豆","叫我小米"};
    for (size_t i=0;i<sizeof private/sizeof *private;i++) {
        assert(toy_memory_is_private(private[i]));
        toy_memory_context(private[i],hint,sizeof hint);
        assert(!*hint);
    }
    assert(!toy_memory_is_private("给我放小火车"));
    assert(!toy_memory_is_private("小鸟为什么会飞"));
    assert(!toy_memory_is_private(NULL));
}
static void control_tests(void)
{
    ask("我喜欢小船","小船");
    ask("关闭记忆","关");
    ask("我喜欢飞机","关");
    ask("我喜欢什么","关");
    assert(!has("飞机"));
    toy_memory_context("给我放喜欢的",hint,sizeof hint);
    assert(!*hint);
    ask("开启记忆","开");
    ask("我喜欢什么","小船");
    ask("叫我宝宝","宝宝");
    ask("请忘掉所有记忆","忘");
    assert(!has("宝宝") && !has("小船"));
    ask("我叫什么名字","还不");
    ask("记住我喜欢小鱼","小鱼");
    ask("关闭记忆","关");
    ask("忘记所有","忘");
    assert(!has("小鱼"));
    ask("开启记忆","开");
}
static void failure_tests(void)
{
    ask("我喜欢磁悬浮","磁悬浮");
    for (fail=OPEN_ERROR;fail<=VERIFY_ERROR;fail++) {
        ask("我喜欢火车","没能");
        assert(!has("火车"));
    }
    fail=GOOD;
    char tiny[2]="A";
    assert(!toy_memory_turn("叫我小米",tiny,sizeof tiny) && !*tiny && !has("小米"));
    toy_memory_context("我喜欢的",tiny,sizeof tiny);
    assert(!*tiny);
    assert(!toy_memory_turn("我喜欢飞机",NULL,0));
    toy_memory_context("随便",NULL,0);
    assert(!handles);
    memset(saved,0xff,length);
    ask("我喜欢什么","没能");
    toy_memory_context("我喜欢的",hint,sizeof hint);
    assert(!*hint);
}
int main(int argc,char **argv)
{
    assert(argc==3);
    if (!strcmp(argv[1],"create")) {
        setup();
        FILE *f=fopen(argv[2],"wb");
        assert(f && fwrite(saved,1,length,f)==length && !fclose(f));
    } else {
        FILE *f=fopen(argv[2],"rb");
        assert(f);
        length=fread(saved,1,sizeof saved,f);
        assert(length && !fclose(f));
        preference_tests();
        privacy_tests();
        control_tests();
        failure_tests();
    }
    puts("toy memory passed");
}

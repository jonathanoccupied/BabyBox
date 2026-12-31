// SPDX-License-Identifier: Apache-2.0
// The stream callback borrows fragments, never a catalog pointer or a network handle.
static void played(unsigned id)
{
    uint8_t packet[3209]={5};
    packet[4]=(uint8_t)id;
    memcpy(packet+3204, "\xff\xd8z\xff\xd9",5);
    media_capture_begin(id,ASSET,sizeof packet);
    media_capture_write(packet,1);
    media_capture_write(packet+1,sizeof packet-1);
    media_capture_end(true);
}

static void music_position_test(void)
{
    // Frame 0 contains a larger cover. Later frames have independently
    // sized images, alternating 50 ms and 100 ms PCM payloads.
    static uint8_t data[80000];
    const unsigned jpeg[]={66049,5,4,7};
    const unsigned pcm[]={1600,3200,1600,3200};
    size_t size=0;
    for (unsigned i=0;i<4;++i) {
        unsigned char *p=data+size;
        p[0]=(uint8_t)jpeg[i];
        p[1]=(uint8_t)(jpeg[i]>>8);
        p[2]=(uint8_t)(jpeg[i]>>16);
        p[3]=pcm[i]==1600 ? 0x80 : 0;
        p[4]=(uint8_t)(i+1);
        p+=4+pcm[i];
        p[0]=p[jpeg[i]-2]=0xff;
        p[1]=0xd8;
        p[jpeg[i]-1]=0xd9;
        size+=4+pcm[i]+jpeg[i];
    }
    char catalog[128];
    int n=snprintf(catalog,sizeof catalog,"[{\"id\":23,\"kind\":3,\"name\":\"Music\",\"tags\":\"\","
                   "\"bytes\":%zu,\"asset\":\"" ASSET "\"}]",size);
    assert(n>0 && (size_t)n<sizeof catalog);
    cycle(catalog);
    media_capture_begin(23,ASSET,size);
    media_capture_write(data,size);
    media_capture_end(true);
    online=false;
    const unsigned checks[][3]={{0,0,1},{49,0,1},{50,50,2},{149,50,2},
        {150,150,3},{199,150,3},{200,200,4},{299,200,4},{300,200,4},{UINT32_MAX,200,4}};
    for (size_t i=0;i<sizeof checks/sizeof checks[0];i++) {
        uint8_t prefix[5];
        assert(media_cached_open(23));
        assert(media_cached_seek_music(checks[i][0])==checks[i][1]);
        assert(media_cached_read(prefix,5)==5 && prefix[4]==checks[i][2]);
        assert(!media_cached_seek_music(150)); // Never reposition an active read.
        media_cached_close();
    }
    assert(!media_cached_seek_music(150));
    online=true;
    assert(media_cached_open(23));
    cycle("[]"); // A simultaneous catalog withdrawal does not release the pinned bytes.
    assert(media_cached_seek_music(150)==150);
    media_cached_close();
    assert(!media_cached_open(23));
}

static void demand_test(void)
{
    const char *catalog="[" MOVIE "," AUDIO "," VOICE "," PICK(42,23,"图片") "]";
    unsigned ids[4]={0};
    media_sync_start();
    cycle(catalog);
    char label[145],asset[33];
    assert(media_audio_label(23,label,sizeof label,asset)==APP_MUSIC);
    assert(!strcmp(label,"ABC Song") && !strcmp(asset,ASSET));
    assert(!media_audio_label(21,label,sizeof label,asset));
    asset[0]=0;
    assert(app_link_music_asset(23,asset) && !strcmp(asset,ASSET));
    assert(!app_link_music_asset(23,NULL) && !app_link_music_asset(24,asset));
    assert(!app_link_music_asset(0,asset));
    assert(!files && !fetches && app_link_items(23,ids,4)==1 && ids[0]==42);
    assert(app_link_item(4,0,0)==24 && app_link_item(3,23,-1)==23);
    assert(!app_link_items(5,ids,4) && !app_link_item(1,0,1));
    uint8_t packet[3209]={5};
    packet[4]=23;
    memcpy(packet+3204,"\xff\xd8z\xff\xd9",5);
    // Neither a short read, a bad marker, a mismatched version, nor a cancellation
    // may publish partial bytes under a valid asset name.
    media_capture_begin(23,ASSET,sizeof packet);
    media_capture_write(packet,3000);
    media_capture_end(true);
    assert(!media_cached_open(23));
    media_capture_begin(23,ASSET,sizeof packet);
    media_capture_write(packet,sizeof packet);
    media_capture_end(false);
    assert(!media_cached_open(23));
    media_capture_begin(23,"ffffffffffffffffffffffffffffffff",sizeof packet);
    media_capture_write(packet,sizeof packet);
    media_capture_end(true);
    assert(!media_cached_open(23));
    packet[3208]=0;
    media_capture_begin(23,ASSET,sizeof packet);
    media_capture_write(packet,sizeof packet);
    media_capture_end(true);
    assert(!media_cached_open(23));
    played(23);
    size_t before=free_bytes;
    free_bytes=4*MIB + 640*1024;
    media_capture_begin(21,ASSET,sizeof packet);
    media_capture_end(false);
    free_bytes=before;
    read_one(23); // A cancelled selection under pressure must not discard the only copy.
    played(21);
    played(24);
    online=false;
    assert(!app_link_item(23,0,0));
    read_one(23); read_one(21); read_one(24);
    online=true;
    cycle(catalog);
    assert(!files && !fetches);
    cycle("[" PICK(55,23,"---") "]");
    assert(app_link_item(23,0,0)==55 && !media_cached_open(23));
    cycle("[]");
    assert(!media_cached_open(23) && !app_link_item(3,0,0));
    music_position_test();
    puts("Cold metadata only, four kinds, validated stream tee, offline replay and withdrawal PASS");
}

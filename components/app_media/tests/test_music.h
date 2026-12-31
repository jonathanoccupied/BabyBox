#pragma once

// A changing JPEG size and mixed 10/20 fps audio explicitly rule out byte-rate seeking.
enum { SONG_TOKEN=777, FIRST_PACKET=4+3200+7, SECOND_PACKET=4+1600+4, SONG_MS=250 };
static uint8_t song_wire[FIRST_PACKET+SECOND_PACKET+4+3200+5];
static int16_t song_pcm[16*SONG_MS];
enum { COLD_SONG, SEEK_SONG, EXACT_SEEK, READ_FAIL, OPEN_FAIL, BAD_SKIP, HALF_PACKET,
       PAST_END, AT_END, BAD_MARKER, STOP_SKIP, PCM_SONG, PCM_FAIL, REPLAY_SONG };
static const struct {
    unsigned requested, skipped, end_ms;
    int event;
} songs[] = {
    [COLD_SONG]   = {179,  0, 250, APP_MEDIA_DONE},
    [SEEK_SONG]   = {149,100, 250, APP_MEDIA_DONE},
    [EXACT_SEEK]  = {150,150, 250, APP_MEDIA_DONE},
    [READ_FAIL]   = { 25,  0, 100, APP_MEDIA_ERROR},
    [OPEN_FAIL]   = {100,  0, 100, APP_MEDIA_ERROR},
    [BAD_SKIP]    = {125,150, 125, APP_MEDIA_ERROR},
    [HALF_PACKET] = {125, 25, 125, APP_MEDIA_ERROR},
    [PAST_END]    = {275,  0, 275, APP_MEDIA_ERROR},
    [AT_END]      = {250,  0, 250, APP_MEDIA_ERROR},
    [BAD_MARKER]  = {175,  0, 175, APP_MEDIA_ERROR},
    [STOP_SKIP]   = {175,  0,   0, 0},
    [PCM_SONG]    = {127,  0, 250, APP_MEDIA_DONE},
    [PCM_FAIL]    = {100,  0, 100, APP_MEDIA_ERROR},
    [REPLAY_SONG] = {  0,  0, 250, APP_MEDIA_DONE},
};
static unsigned song, song_start;

static void make_song(void)
{
    for (unsigned i=0; i<16*SONG_MS; i++) song_pcm[i]=(int16_t)(i+1);
    uint8_t *packet=song_wire;
    size_t offset=0;
    for (unsigned i=0; i<3; i++) {
        size_t audio=i==1 ? 1600 : 3200;
        unsigned jpeg=i==0 ? 7 : i==1 ? 4 : 5;
        packet[0]=(uint8_t)jpeg;
        packet[3]=i==1 ? 128 : 0;
        memcpy(packet+4,(uint8_t *)song_pcm+offset,audio);
        offset+=audio;
        packet+=4+audio;
        packet[0]=255;
        packet[1]=216;
        packet[jpeg-2]=255;
        packet[jpeg-1]=217;
        packet+=jpeg;
    }
    assert(packet==song_wire+sizeof song_wire);
}

static bool open_song(unsigned clip, unsigned start_ms, unsigned *skipped_ms)
{
    assert(clip==200+song && start_ms==song_start && skipped_ms);
    assert(app_media_position_ms(SONG_TOKEN)==song_start);
    if (song==OPEN_FAIL) return false;
    assert(open_clip(clip));
    *skipped_ms=songs[song].skipped;
    if (*skipped_ms==100) cursor=FIRST_PACKET;
    if (*skipped_ms==150) cursor=FIRST_PACKET+SECOND_PACKET;
    return true;
}

static int read_song(void *dst,size_t bytes)
{
    assert(connected && bytes && bytes<=4096 && cursor<=sizeof song_wire);
    assert(song!=BAD_SKIP && song!=HALF_PACKET);
    if (cursor==FIRST_PACKET && song==READ_FAIL) return -1;
    if (cursor==FIRST_PACKET && song==STOP_SKIP) app_media_stop();
    if (bytes>71) bytes=71;
    if (bytes>sizeof song_wire-cursor) bytes=sizeof song_wire-cursor;
    memcpy(dst,song_wire+cursor,bytes);
    cursor+=bytes;
    return (int)bytes;
}

static void verify_music(const int16_t *samples,size_t count)
{
    if (stage<58) return;
    unsigned position=song_start*16+samples_out-baseline_samples;
    assert(count==400 && song!=STOP_SKIP && frames==baseline_frames);
    assert(app_media_position_ms(SONG_TOKEN)==(position/16<SONG_MS ? position/16 : SONG_MS));
    for (size_t i=0; i<count; ++i)
        assert(samples[i]==(position+i<16*SONG_MS ? song_pcm[position+i] : 0));
    if (song==PCM_SONG && samples_out==baseline_samples) app_media_pause(true);
}

static void finish_song(void)
{
    assert(!connected && opens==closes && frames==baseline_frames);
    assert(app_media_position_ms(SONG_TOKEN)==songs[song].end_ms);
    if (song==STOP_SKIP) {
        assert(samples_out==baseline_samples && events==baseline_events && cursor==FIRST_PACKET+4);
    } else {
        assert(events==baseline_events+1 && last_event==songs[song].event && last_token==SONG_TOKEN);
        unsigned drain=last_event==APP_MEDIA_DONE ? 100 : 0;
        assert(samples_out-baseline_samples==(songs[song].end_ms-song_start+drain)*16);
    }
    fail_writes=false;
}

static void drive_music(void)
{
    if (stage==58) {
        make_song();
        jpeg_case=7;
        assert(!app_media_stream_music(200,1,0,NULL,read_song,close_clip));
        assert(!app_media_stream_music(200,1,0,open_song,NULL,close_clip));
        assert(!app_media_stream_music(200,1,0,open_song,read_song,NULL));
        assert(app_media_pcm_ms(sizeof song_pcm)==SONG_MS);
        assert(app_media_pcm_ms(sizeof song_pcm-2)==SONG_MS-1);
        assert(!app_media_play_music(NULL,sizeof song_pcm,1,0));
        assert(!app_media_play_music((uint8_t *)song_pcm,sizeof song_pcm-1,1,0));
        assert(!app_media_play_music((uint8_t *)song_pcm,sizeof song_pcm,1,SONG_MS));
        assert(!app_media_play_music((uint8_t *)song_pcm,sizeof song_pcm,1,UINT32_MAX));
    } else {
        finish_song();
        if (++song==sizeof songs/sizeof songs[0]) {
            puts("music resume, packet seek, fallback, pause, error position and cancellation PASS");
            longjmp(exit_test,1);
        }
    }
    baseline_frames=frames;
    baseline_events=events;
    baseline_samples=samples_out;
    song_start=songs[song].requested/25*25;
    song_wire[4+3200]=song==BAD_MARKER ? 0 : 255;
    if (song==PCM_SONG || song==PCM_FAIL) {
        fail_writes=song==PCM_FAIL;
        assert(app_media_play_music((uint8_t *)song_pcm,sizeof song_pcm,SONG_TOKEN,songs[song].requested));
    } else {
        assert(app_media_stream_music(200+song,SONG_TOKEN,songs[song].requested,open_song,read_song,close_clip));
    }
    assert(!app_media_position_ms(SONG_TOKEN));
}

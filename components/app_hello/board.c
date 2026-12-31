// Device adapter. The GSP render task is the only owner of toy_t.
#include "port.h"
#include "bear_image.h"
#include "app_media.h"
#include "app_media_frames.h"
#include "app_link.h"
#include "app_speech.h"
#include "library.h"
#include "reading/game.h"
#include "lab/audio.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include <string.h>
#include <stdlib.h>
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include <stdatomic.h>

enum { LIBRARY_SUBTYPE=0x42, INPUT_QUEUE=16, PROMPT=4, REPORT_FRAMES=100 };
_Static_assert((int)WIDTH==(int)APP_MEDIA_FRAME_SIDE && (int)HEIGHT==(int)APP_MEDIA_FRAME_SIDE,"video dimensions");
static const char *TAG="babybox_io";
// One board per process. Mapping, buffers and service tasks remain live until reboot.
static struct {
    library_t lib;
    esp_partition_mmap_handle_t map;
    QueueHandle_t inputs;
    SemaphoreHandle_t frame_lock;
    app_media_frames_t frames; // Worker and renderer exchange ownership under frame_lock.
    unsigned route; // Render task only. Callbacks carry the route that produced them.
    atomic_uint preparing; // Recognition worker publishes, renderer consumes.
    bool video, sound, microphone, home, settings;
} board;

unsigned port_now(void) { return (unsigned)(esp_timer_get_time()/1000); }
const uint16_t *port_bear(unsigned index) { return bear_image(index); }
unsigned port_voice_level(void) { return app_speech_voice_level(); }
bool port_thinking(void) { return app_speech_route_thinking(board.route); }
bool port_preparing_reply(void)
{
    return board.route && atomic_load(&board.preparing)==board.route;
}

static void reply_started(void)
{
    // Keep this generation through the gap between TTS completion and dequeue.
    atomic_store(&board.preparing,app_speech_recognition_route());
}

void *port_pixels(void) { return app_media_alloc_frame(); }

static void submit(input_t event)
{
    if (xQueueSend(board.inputs,&event,0)!=pdPASS) ESP_LOGW(TAG,"Input queue full");
}

static bool spoken_action(int action)
{
    return (action>=WAKE && action<=TIMEOUT) || (action>=NOT_FOUND && action<=SERVICE_ERROR);
}

static void speech(int command, unsigned route, unsigned clip)
{
    _Static_assert((int)APP_SPEECH_TIMEOUT==(int)TIMEOUT && (int)APP_SPEECH_WAKE==(int)WAKE,"voice ABI");
    if (spoken_action(command))
        submit((input_t){.action=(action_t)command,.token=route,.clip=clip});
}

static void log_video(app_media_frame_stats_t stats)
{
    ESP_LOGI(TAG,"video received=%u displayed=%u span_ms=%u max_gap_ms=%u "
             "first_ms=%u ui_gap_ms=%u overwritten=%u",
             stats.received,stats.displayed,stats.last_ms-stats.first_ms,stats.max_gap_ms,
             stats.first_ms-stats.selected_ms,stats.max_ui_gap_ms,stats.overwritten);
}

static void media(int kind, unsigned token)
{
    const action_t map[]={IGNORE,FINISHED,SAVED,EMPTY,FAILED,AUTO_STOP};
    if ((kind==APP_MEDIA_DONE || kind==APP_MEDIA_ERROR) && board.video &&
        xSemaphoreTake(board.frame_lock,portMAX_DELAY)==pdTRUE) {
        const app_media_frame_stats_t stats=board.frames.stats;
        const bool report=board.frames.active && board.frames.token==token && stats.received;
        xSemaphoreGive(board.frame_lock);
        if (report) log_video(stats);
    }
    if (kind>=APP_MEDIA_DONE && kind<=APP_MEDIA_FINISH_REQUEST) submit((input_t){map[kind],token,0});
}

static void frame(uint16_t **pixels,unsigned token)
{
    if (!board.video || xSemaphoreTake(board.frame_lock,portMAX_DELAY)!=pdTRUE) return;
    app_media_frames_publish(&board.frames,pixels,token,port_now());
    const app_media_frame_stats_t stats=board.frames.stats;
    const bool report=board.frames.active && token==board.frames.token &&
                      stats.received && stats.received%REPORT_FRAMES==0;
    xSemaphoreGive(board.frame_lock);
    if (report) log_video(stats);
}

bool port_frame(uint16_t **pixels)
{
    if (!board.video || xSemaphoreTake(board.frame_lock,0)!=pdTRUE) return false;
    bool ready=app_media_frames_take(&board.frames,pixels,port_now());
    xSemaphoreGive(board.frame_lock);
    return ready;
}

// Invalidate pending frames before posting any command that replaces playback.
// An in-flight old decode keeps its slot even if it finishes after this point.
static bool select_frames(toy_t state)
{
    bool movie=state.fx==PLAY && state.screen==MOVIE;
    if (!board.video) return !movie;
    if (xSemaphoreTake(board.frame_lock,portMAX_DELAY)!=pdTRUE) return false;
    app_media_frames_select(&board.frames,state.token,port_now());
    board.frames.active=movie;
    xSemaphoreGive(board.frame_lock);
    return true;
}

input_t port_input(void)
{
    input_t input={0};
    if (board.inputs) xQueueReceive(board.inputs,&input,0);
    bool spoken=spoken_action(input.action);
    if (spoken && (input.token!=board.route || (input.action==WAKE && !board.home))) {
        return (input_t){0};
    }
    if (spoken) atomic_store(&board.preparing,0);
    return input;
}

static bool map_library(void)
{
    const esp_partition_t *p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,LIBRARY_SUBTYPE,"library");
    const void *base=NULL;
    if (!p || esp_partition_mmap(p,0,p->size,ESP_PARTITION_MMAP_DATA,&base,&board.map)!=ESP_OK) return false;
    if (!library_open(&board.lib,base,p->size)) {
        esp_partition_munmap(board.map);
        return false;
    }
    ESP_LOGI(TAG,"Validated %u library entries",board.lib.count);
    return true;
}

bool port_init(void)
{
    board.inputs=xQueueCreate(INPUT_QUEUE,sizeof(input_t));
    if (!board.inputs) return false;
    board.frame_lock=xSemaphoreCreateMutex();
    board.frames.back=board.frame_lock ? port_pixels() : NULL;
    board.video=board.frames.back!=NULL;
    bool library=map_library();
    app_speech_set_mode(APP_SPEECH_MUTED);
    app_media_set_reference(app_speech_playback);
    app_media_set_stream_pause(app_link_stream_pause);
    board.sound=app_media_start_exchange(media,frame)==ESP_OK;
    app_link_on_reply_start(reply_started);
    app_link_on_reply_ready(app_speech_reply_ready);
    app_link_on_turn_active(app_speech_turn_active);
    app_speech_set_cloud(app_link_online,app_link_recognize);
    app_speech_set_partial(app_link_partial);
    board.microphone=app_speech_start(speech,app_media_pcm)==ESP_OK;
    ESP_LOGI(TAG,"speaker=%d microphone=%d video=%d library=%d",board.sound,
             board.microphone,board.video,library);
    return board.sound && board.microphone && library;
}

void port_close(void) { /* Production has no shutdown path. */ }

unsigned port_item(unsigned kind,unsigned current,int delta)
{
    return app_link_item(kind,current,delta);
}

unsigned port_gallery_revision(void) { return app_link_gallery_revision(); }

unsigned port_items(unsigned kind,unsigned *ids,unsigned capacity)
{
    return app_link_items(kind,ids,capacity);
}

void port_preload(unsigned clip) { app_link_preload(clip); }
bool port_audio(unsigned clip,app_link_audio_t *out) { return app_link_audio(clip,out); }
bool port_music_asset(unsigned clip,char asset[33]) { return app_link_music_asset(clip,asset); }
unsigned port_local_song_ms(int track)
{
    return app_media_pcm_ms(library_get(&board.lib,SONG,track,NULL).length);
}
unsigned port_position(unsigned token) { return app_media_position_ms(token); }
const uint16_t *port_photo(unsigned clip) { return app_link_photo(clip); }

const uint16_t *port_thumbnail(unsigned clip)
{
    return app_link_thumbnail(clip);
}

unsigned port_messages(void)
{
    int count=app_media_message_count();
    return count>0 ? (unsigned)count : 0;
}

int port_tracks(screen_t screen)
{
    int count=library_count(&board.lib,screen);
    return count+(screen==MESSAGES ? app_media_message_count() : 0);
}

static bool play_track(toy_t state)
{
    if (state.clip>=RECORDING_BASE) {
        unsigned number=state.clip-RECORDING_BASE;
        return state.screen==MESSAGES && number && number<=RECORDING_LIMIT &&
               app_media_message_play_ordinal(number-1,state.token);
    }
    if (state.clip) {
        if (state.screen==MESSAGES && state.clip>=0x60000000 && state.clip<=0x7ffffffe)
            return app_media_speak(state.clip,state.token,app_link_open,app_link_read,app_link_close);
        if (state.screen==SONG)
            return app_media_stream_music(state.clip,state.token,state.start_ms,app_link_open_music,
                                          app_link_read,app_link_close);
        if (state.screen!=MOVIE)
            return app_media_stream_audio(state.clip,state.token,app_link_open,app_link_read,app_link_close);
        return app_media_stream(state.clip,state.token,app_link_open,app_link_read,app_link_close);
    }
    int index=state.track;
    if (state.screen==MESSAGES) {
        int n=app_media_message_count();
        if (index<n) return app_media_message(index,state.token);
        index-=n;
    }
    bool video=state.screen==MOVIE;
    clip_t clip=library_get(&board.lib,state.screen,index,NULL);
    if (state.screen==SONG)
        return app_media_play_music(clip.data,clip.length,state.token,state.start_ms);
    return app_media_play(clip.data,clip.length,video,state.token);
}

const uint8_t *port_story_audio(size_t *size)
{
    clip_t clip=library_get(&board.lib,11,0,"story");
    *size=clip.length;
    return clip.data;
}

const uint8_t *port_lab_hints(size_t *size)
{
    clip_t clip=library_get(&board.lib,8,0,"hints");
    *size=clip.length;
    return clip.data;
}

const uint8_t *port_lab_audio(size_t *size)
{
    clip_t clip=library_get(&board.lib,7,0,"lab");
    *size=clip.length;
    return clip.data;
}

const uint8_t *port_pictures(size_t *length)
{
    // UI thread only. The atlas lives as long as the firmware's lesson bank.
    static uint8_t *atlas;
    static bool failed;
    if (!atlas && !failed) {
        size_t size=LESSON_ATLAS_BYTES;
        atlas=heap_caps_malloc(size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!library_read_atlas(&board.lib,atlas,size)) {
            free(atlas);
            atlas=NULL;
            failed=true;
            ESP_LOGW("reading","Pictures unavailable");
        }
    }
    *length=atlas ? LESSON_ATLAS_BYTES : 0;
    return atlas;
}

const uint8_t *port_explore(size_t *size)
{
    clip_t extra=library_get(&board.lib,10,0,"explore");
    *size=extra.length;
    return extra.data;
}

const uint8_t *port_course(size_t *size)
{
    // Called on the UI thread. Lesson cards borrow immutable data across rounds.
    static uint8_t *course;
    clip_t clip=library_get(&board.lib,6,0,"reading");
    *size=library_course_size(clip);
    if (!*size || !memcmp(clip.data,"RE01",4)) return clip.data;
    if (!course) {
        course=heap_caps_malloc(*size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!library_read_course(clip,course,*size)) {
            free(course);
            course=NULL;
            *size=0;
            ESP_LOGW(TAG,"Reading pack unavailable");
        }
    }
    return course;
}

const uint8_t *port_caption_font(size_t *size)
{
    clip_t font=library_get(&board.lib,5,0,"zh24");
    *size=font.length;
    return font.data;
}

unsigned port_caption(char *dst,size_t capacity)
{
    return app_link_caption(dst,capacity);
}

bool port_set_volume(unsigned level)
{
    return level>=1 && level<=85 && app_media_set_volume(level);
}

static void microphone(toy_t state)
{
    board.home=!board.settings && toy_page(state)==HOUSE;
    app_speech_allow_wake(board.home);
    board.route=app_speech_set_mode(board.settings ? APP_SPEECH_MUTED : (int)state.mic);
}

void port_settings(bool active,toy_t state)
{
    board.settings=active;
    microphone(state);
}

bool port_effect(toy_t state)
{
    microphone(state);
    _Static_assert((int)RECORDING==(int)APP_SPEECH_RECORDING,"microphone ABI");
    // Preserve interrupted media as context for commands. A temporary
    // speech clip is not a playable library identifier.
    bool reply=state.clip>=0x60000000 && state.clip<=0x7ffffffe;
    app_link_set_device_state(reply ? ASK : toy_audio(state) ? toy_page(state) : state.screen,
                              reply ? 0 : state.photo_clip ? state.photo_clip : state.clip);
    if ((state.fx==PLAY || state.fx==SAY || state.fx==STOP || state.fx==CAPTURE) &&
        !select_frames(state)) return false;
    switch (state.fx) {
    case SAY: {
        clip_t clip=library_get(&board.lib,PROMPT,0,state.prompt);
        return app_media_play(clip.data,clip.length,false,state.token);
    }
    case PLAY: return play_track(state);
    case HOLD: app_media_pause(true); break;
    case CONTINUE: app_media_pause(false); break;
    case STOP: app_link_end_dialogue(); port_stop_narration(); break;
    case CAPTURE:
        app_link_end_dialogue();
        if (!board.microphone || !board.sound) return false;
        app_media_record(state.token);
        break;
    case COMMIT:
        if (state.wake_after_save) app_media_finish_on_wake();
        else app_media_finish();
        break;
    case IDLE: break;
    }
    return true;
}

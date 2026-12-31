#pragma once
#include <stdint.h>
#include <stddef.h>
#include "toy.h"
#include "../app_link/include/app_link.h"
enum { WIDTH=480, HEIGHT=480, TICK_MS=20 };
typedef struct { action_t action; unsigned token, clip; } input_t;
bool port_init(void);
void port_close(void);
bool port_effect(toy_t state);
bool port_set_volume(unsigned level);
void port_settings(bool active,toy_t state);
unsigned port_now(void);
input_t port_input(void);
int port_tracks(screen_t screen);
// Verified, locally saved recordings only. Excludes bundled sample clips.
unsigned port_messages(void);
bool port_audio(unsigned clip,app_link_audio_t *out);
bool port_music_asset(unsigned clip,char asset[33]);
unsigned port_local_song_ms(int track);
unsigned port_position(unsigned token);
const uint16_t *port_photo(unsigned clip);
unsigned port_item(unsigned kind,unsigned current,int delta);
unsigned port_gallery_revision(void);
unsigned port_items(unsigned kind,unsigned *ids,unsigned capacity);
void port_preload(unsigned clip);
// Native 224 x 224 RGB565. Valid until the next request. NULL while loading.
const uint16_t *port_thumbnail(unsigned clip);
// Borrow one native RGB565 frame until the next successful port_bear call.
const uint16_t *port_bear(unsigned index);
unsigned port_voice_level(void);
bool port_thinking(void);
// Synthesis has begun for this command and the UI has not taken its result yet.
bool port_preparing_reply(void);
// The font is immutable until port_close(). A caption snapshot returns its
// revision and writes a NUL-terminated UTF-8 prefix into the caller's buffer.
const uint8_t *port_caption_font(size_t *size);
unsigned port_caption(char *dst,size_t capacity);
// On success the port may exchange its ready frame with *pixels. Each side
// owns its resulting allocation. A failed poll leaves the pointers unchanged.
bool port_frame(uint16_t **pixels);
void *port_pixels(void);

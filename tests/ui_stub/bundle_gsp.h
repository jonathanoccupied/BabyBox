#pragma once
#include "esp_gsp.h"
#include "toy.h"
enum {
    GSP_TOY_BIND_HOME,GSP_TOY_BIND_MOVIE,GSP_TOY_BIND_SONG,GSP_TOY_BIND_NOTES,
    GSP_TOY_BIND_RECORD,GSP_TOY_BIND_QUESTION,
    GSP_TOY_BIND_HOUSE,GSP_TOY_BIND_PLAY,
    GSP_TOY_BIND_PAUSE,GSP_TOY_BIND_FINISH,GSP_TOY_BIND_RED,
    GSP_TOY_BIND_FILM,GSP_TOY_BIND_POSTER,GSP_TOY_BIND_BEAR,
    GSP_TOY_BIND_BACKUP,GSP_TOY_BIND_EARS,GSP_TOY_BIND_PONDER
};
extern bool visible[32];
extern int pos[7];
#define POSITION(name, page) \
static inline int gsp_toy_##name##_set_x(void *ui,int x) { (void)ui; pos[page]=x; return 0; }
POSITION(home,HOUSE)
POSITION(movie,MOVIE)
POSITION(song,SONG)
POSITION(notes,MESSAGES)
POSITION(record,REC)
POSITION(question,ASK)

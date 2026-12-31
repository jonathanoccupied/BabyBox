#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
    const uint8_t *data;
    size_t length;
} clip_t;
typedef struct {
    const uint8_t *base;
    unsigned count;
} library_t;
bool library_open(library_t *out, const void *data, size_t size);
int library_count(const library_t *lib, unsigned kind);
clip_t library_get(const library_t *lib, unsigned kind, int index, const char *name);
bool library_read_atlas(const library_t *lib,uint8_t *out,size_t size);
size_t library_course_size(clip_t clip);
bool library_read_course(clip_t clip,uint8_t *out,size_t size);

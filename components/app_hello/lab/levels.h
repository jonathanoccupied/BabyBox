// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "lab.h"

enum { LAB_LEVELS=30, LAB_RETRY_X=155, LAB_NEXT_X=325, LAB_BUTTON_Y=410,
       LAB_MIN_ARM=64, LAB_MAX_ARM=160, LAB_ARM_STEP=32 };

static inline int lab_limit(lab_page_t page) { return page==LAB_ENGINEER ? 15 : LAB_LEVELS; }
static inline bool advanced(const lab_t *s) { return s->page==LAB_ENGINEER || s->level>3; }

void lab_level(lab_t *s,lab_page_t page,int level,unsigned now);
void lab_match(lab_t *s);

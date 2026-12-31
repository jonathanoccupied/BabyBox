// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "lab.h"

enum { LAB_STEP_MS=10, LAB_START=91, LAB_LOW=158, LAB_PIVOT=240 };
void lab_set_ball(lab_t *s,int x);
void lab_drop(lab_t *s,int item,int y);
void lab_project(lab_t *s,int x);
// A fixed step may finish an experiment and return a single feedback cue.
lab_cue_t lab_step(lab_t *s);

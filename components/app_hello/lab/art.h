// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../reading/drawing.h"
#include "lab.h"

void lab_oval(canvas_t p,int x,int y,int rx,int ry,int color);
void lab_star(canvas_t p,int x,int y,int r);
void lab_ball(canvas_t p,int x,int y,int size);
void lab_bell(canvas_t p,int x,int y,int size,int swing);
void lab_item(canvas_t p,int index,int x,int y,int size);
void lab_beam(canvas_t p,const lab_t *g,bool small);
void lab_torch(canvas_t p,int x,int y,int size);
void lab_bunny(canvas_t p,int x,int y,int height,int color);

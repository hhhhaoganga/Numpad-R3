#pragma once
#include "panel/private.h"

typedef struct {
    int x, y, index, level, base, phase;
    uint32_t time;
} EffectFrame;

typedef RgbQ3 (*EffectRenderer)(EffectFrame frame);
RgbQ3 hue(int phase, int level);
int ease(int x, int span);
int xpos(int i);
int ypos(int i);
RgbQ3 Fx_Wave(EffectFrame frame);
RgbQ3 Fx_Wheel(EffectFrame frame);
RgbQ3 Fx_Breath(EffectFrame frame);
RgbQ3 Fx_Stars(EffectFrame frame);
RgbQ3 Fx_Scan(EffectFrame frame);
RgbQ3 Fx_Ripple(EffectFrame frame);
RgbQ3 Fx_Rain(EffectFrame frame);
RgbQ3 Fx_Solid(EffectFrame frame);

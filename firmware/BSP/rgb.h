#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { RGB_COUNT = 17 };

bool Rgb_Init(void);

enum { RGB_CHASE, RGB_RED, RGB_GREEN, RGB_BLUE, RGB_OFF, RGB_FIRST, RGB_SECOND, RGB_HOLD };

bool Rgb_Service(void);
#include "dither.h"
bool Rgb_Show(const RgbQ3 grb[RGB_COUNT]);

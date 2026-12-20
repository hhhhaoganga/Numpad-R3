#pragma once
#include <stdint.h>
#define RINGS 128

typedef struct {
    uint32_t born;
    uint8_t key;
} Wavefront;

extern Wavefront waves[RINGS];

#pragma once
#include "panel/private.h"

enum { PET_KEY_MS = 160, PET_SUBFRAMES = 4, PET_STEP_MS = PET_KEY_MS / PET_SUBFRAMES, PET_PHASES = 48 };

/* One companion. The portrait and zoom are cosmetic and never reset care. */
typedef struct {
    uint8_t food, water;
    uint16_t xp;
} Pal;

typedef struct {
    Pal pal;
    uint32_t utc, minuteStart, frameStart;
    uint16_t local;
    uint8_t which, phase, subframe, action, left;
    bool clock, selected, close;
    uint8_t credit[2];
} PetState;

extern PetState pet;
void pet_action(int cmd);
void pet_init(void);
void pet_tick(uint32_t now);
int pet_level(unsigned xp);
Pal pal_unpack(const uint8_t *q);
bool pal_valid(Pal p);

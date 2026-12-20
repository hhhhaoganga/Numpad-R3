#pragma once
#include <stdio.h>
#include <assert.h>
#include "panel/inspector.h"
#include "dither.h"
extern uint32_t mock[256][8];
static uint32_t ms;

static inline void release(void) {
    for (int i = 0; i < 4; i++)
        Pad_Sample(false, false, 0, 0, ms += 10);
}

static inline void tap(int x, int y) {
    for (int i = 0; i < 5; i++)
        Pad_Sample(true, true, 300 + 14 * x, 290 + 11 * y, ms += 10);
    release();
}

static inline void preview(const char *name) {
    Page p = {.rgb = 1};
    uint8_t b[3840];
    FILE *f = fopen(name, "wb");
    assert(f);
    for (unsigned i = 0; i < 320; i += 8) {
        Page_Render(b, i, &p);
        fwrite(b, 1, 3840, f);
    }
    fclose(f);
}

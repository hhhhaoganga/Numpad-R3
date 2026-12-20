#pragma once
#include <stdint.h>
#include "r3_protocol.h"
#include <stdbool.h>

/* Studio and the touch panel exchange a slider POSITION, not a PWM code.
 * 100% -> 30 on the wire -> one full channel shared by all colours. */
enum { PHASES = 8, SLIDER_MAX = R3_BRIGHTNESS_MAX, RGB_BUDGET = 255, QMAX = PHASES * RGB_BUDGET };

_Static_assert(QMAX <= UINT16_MAX && RGB_BUDGET <= UINT8_MAX, "GRB channel capacity");

typedef struct {
    uint16_t g, r, b;
} RgbQ3;

static inline unsigned fx_limit(unsigned index) {
    static const uint8_t levels[3] = {2, 12, SLIDER_MAX};
    return levels[index < 3 ? index : 1];
}

/* Square law gives fine control near black. Keep the first three steps
 * distinct and at least as bright as V3.3. Reject invalid inputs dark. */
static inline unsigned rgb_budget(unsigned position) {
    if (position > SLIDER_MAX)
        return 0;
    const unsigned denom = SLIDER_MAX * SLIDER_MAX;
    unsigned value = (RGB_BUDGET * position * position + denom / 2) / denom;
    return value > position ? value : position;
}

static inline unsigned q3_sum(RgbQ3 c) {
    return (unsigned)c.g + c.r + c.b;
}

static inline bool q3_valid(RgbQ3 c) {
    return q3_sum(c) <= QMAX;
}

static inline bool q3_fractional(RgbQ3 c) {
    return ((c.g | c.r | c.b) & (PHASES - 1)) != 0;
}

/* Round cumulative totals, not channels independently. The differences
 * telescope: G+R+B never exceeds 255 even on a dithered subframe. */
static inline uint32_t q3_word(RgbQ3 c, unsigned k, unsigned lamp) {
    static const uint8_t order[PHASES] = {0, 4, 2, 6, 1, 5, 3, 7};
    unsigned bias = order[(k + lamp * 3u) & 7u];
    unsigned g = c.g + bias, gr = g + c.r, all = gr + c.b;
    return ((g >> 3) << 16) | (((gr >> 3) - (g >> 3)) << 8) | ((all >> 3) - (gr >> 3));
}

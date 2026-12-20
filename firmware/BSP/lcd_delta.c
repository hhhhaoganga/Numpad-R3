#include "lcd_delta.h"
#include <string.h>

/* Lossless cache for the flat-colour interface. Four local colours per
 * 8x8 tile + 2 bits per pixel. Complex image tiles are always transmitted,
 * never quantized. No hash collisions, even on icon-to-text transitions. */
enum { TILE = 8, NX = LCD_WIDTH / TILE, NY = LCD_HEIGHT / TILE };

_Static_assert(LCD_ROWS == 8 && NX <= 31 && NX * TILE == LCD_WIDTH && NY * TILE == LCD_HEIGHT, "tile grid");

typedef struct {
    uint16_t palette[4], rows[8];
} Tile;

static Tile cache[NY][NX];
static uint32_t valid[NY];

void Delta_Reset(void) {
    memset(valid, 0, sizeof valid);
}

static bool encode(Tile *t, const uint8_t *src) {
    unsigned n = 0;
    for (unsigned j = 0; j < TILE; ++j) {
        unsigned line = 0;
        for (unsigned i = 0; i < TILE; ++i) {
            uint16_t c = (uint16_t)((src[2 * i] << 8) | src[2 * i + 1]);
            unsigned k = 0;
            while (k < n && t->palette[k] != c)
                ++k;
            if (k == 4)
                return false;
            if (k == n)
                t->palette[n++] = c;
            line = (line << 2) | k;
        }
        t->rows[j] = (uint16_t)line;
        if (j + 1 < TILE)
            src += 2 * LCD_WIDTH;
    }
    return true;
}

uint32_t Delta_Compare(unsigned y, const uint8_t *strip) {
    unsigned row = y / TILE;
    uint32_t changes = 0;
    for (unsigned i = 0; i < NX; ++i) {
        Tile next = {0};
        uint32_t bit = 1u << i;
        if (!encode(&next, strip + 2 * TILE * i)) {
            valid[row] &= ~bit;
            changes |= bit;
            continue;
        }
        if (!(valid[row] & bit) || memcmp(&cache[row][i], &next, sizeof next)) {
            cache[row][i] = next;
            valid[row] |= bit;
            changes |= bit;
        }
    }
    return changes;
}

unsigned Delta_Span(uint32_t *changed, unsigned *x) {
    if (!*changed)
        return 0;
    unsigned start = __builtin_ctz(*changed), end = start;
    do {
        *changed &= ~(1u << end);
        ++end;
    } while (*changed & (1u << end));
    *x = TILE * start;
    return TILE * (end - start);
}

void Delta_Pack(uint8_t *out, const uint8_t *strip, unsigned x, unsigned width) {
    for (unsigned j = 0; j < LCD_ROWS; ++j)
        memcpy(out + 2 * j * width, strip + 2 * (j * LCD_WIDTH + x), 2 * width);
}

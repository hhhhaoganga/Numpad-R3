#include <assert.h>
#include <stdio.h>
#include "panel/inspector.h"
extern uint32_t mock[256][8];

static unsigned light(uint32_t v) {
    return (v >> 16) + ((v >> 8) & 255u) + (v & 255u);
}

static void check_cycle(RgbQ3 q, unsigned lamp) {
    assert(q3_valid(q));
    unsigned g = 0, r = 0, b = 0, ceiling = (q3_sum(q) + 7) / 8;
    for (unsigned k = 0; k < PHASES; k++) {
        uint32_t wire = q3_word(q, k, lamp);
        assert(light(wire) <= ceiling && ceiling <= 255);
        if (!q3_fractional(q))
            assert(wire == q3_word(q, 0, lamp));
        g += wire >> 16;
        r += (wire >> 8) & 255;
        b += wire & 255;
    }
    assert(q.g == g && q.r == r && q.b == b);
}

int main(void) {
    /* Every possible two-channel mix at each Q3 envelope level. */
    for (unsigned a0 = 0; a0 <= QMAX; a0++)
        for (unsigned b = 0; b <= QMAX - a0; b++) {
            check_cycle((RgbQ3){a0, b, 0}, a0);
            check_cycle((RgbQ3){0, a0, b}, b);
            check_cycle((RgbQ3){b, 0, a0}, a0 + b);
        }
    /* Exercise all rounding residues on three channels at peak and below it. */
    for (unsigned g = 0; g <= QMAX; g++)
        for (unsigned r = 0; r <= QMAX - g; r++) {
            unsigned rest = QMAX - g - r;
            for (unsigned b = 0; b < 8 && b <= rest; b++)
                check_cycle((RgbQ3){g, r, rest - b}, r + b);
        }
    assert(!q3_valid((RgbQ3){QMAX + 1, 0, 0}));
    assert(!q3_valid((RgbQ3){2040, 1, 0}));
    assert(!q3_valid((RgbQ3){65535, 65535, 65535}));
    assert(rgb_budget(0) == 0 && rgb_budget(31) == 0 && rgb_budget(255) == 0);
    assert(rgb_budget(1) == 1 && rgb_budget(2) == 2 && rgb_budget(10) == 28);
    assert(rgb_budget(12) == 41 && rgb_budget(15) == 64 && rgb_budget(30) == 255);
    memset(mock, 255, sizeof mock);
    Pad_Init();
    assert(panel.brightness == 2 && panel.limit == 30 && panel.on && panel.fx == WAVE);
    RgbQ3 startup[17];
    assert(Pad_Colors(startup));
    for (int i = 0; i < 17; i++)
        assert(q3_sum(startup[i]) == 2040);
    select_fx(RIPPLE);
    panel.clock = 3000;
    Pad_Keys(1u << 16);
    assert(panel.origin == 16 && panel.ring == 3000);
    assert(Pad_Colors(startup) && q3_sum(startup[16]) == 2040);
    const unsigned limits[] = {2, 12, 30};
    for (int j = 0; j < 3; j++) {
        open_page(FX);
        select_fx(WAVE);
        assert(handle_ui((Point){80 + j * 60, 186}, true, 0));
        assert(panel.brightness == j && panel.limit == limits[j]);
    }
    for (unsigned pos = 1; pos <= 30; pos++) {
        assert(Studio_Set(1, pos));
        uint8_t report[32] = {0};
        Studio_Report(report);
        assert(report[14] == pos);
        assert(rgb_budget(pos) > rgb_budget(pos - 1));
        for (int f = 0; f < EFFECTS; f++) {
            select_fx(f);
            unsigned peak = 0;
            for (int ms = 0; ms <= 6400; ms += 8) {
                panel.clock = ms;
                for (int i = 0; i < 17; i++) {
                    RgbQ3 q = pixel(i);
                    assert(q3_valid(q));
                    for (unsigned k = 0; k < PHASES; k++) {
                        unsigned value = light(q3_word(q, k, i));
                        assert(value <= rgb_budget(pos));
                        if (value > peak)
                            peak = value;
                    }
                }
            }
            assert(peak == rgb_budget(pos));
        }
    }
    select_fx(STATIC_COLOR);
    /* A mixed colour alternates 127/128 and 128/127 across phases. */
    const RgbQ3 grb[] = {{0, 2040, 0},    {1020, 1020, 0}, {2040, 0, 0},
                         {1020, 0, 1020}, {0, 0, 2040},    {0, 1020, 1020}};
    for (int c = 0; c < 6; c++) {
        assert(Studio_Set(3, c + 1) && Pad_Colors(startup));
        for (int i = 0; i < 17; i++) {
            RgbQ3 p = startup[i];
            assert(p.g == grb[c].g && p.r == grb[c].r && p.b == grb[c].b);
            check_cycle(p, i);
            for (int k = 0; k < 8; k++)
                assert(light(q3_word(p, k, i)) == 255);
        }
    }
    assert(Studio_Fx(9, 0) && Pad_Colors(startup));
    for (int i = 0; i < 17; i++)
        assert(q3_sum(startup[i]) == 0);
    puts("PASS: HID 1..30, touch, boot, off, 8 effects x 17 positions x 8 phases, single channel 255, "
         "shared RGB <= 255");
    for (int f = 0; f < EFFECTS; f++) {
        select_fx(f);
        unsigned count[QMAX + 1] = {0};
        unsigned levels = 0;
        for (int ms = 0; ms <= 6400; ms += 8) {
            panel.clock = ms;
            RgbQ3 q = pixel(0);
            assert(q3_valid(q));
            count[q3_sum(q)]++;
        }
        for (int i = 0; i <= QMAX; i++)
            levels += count[i] != 0;
        if (f == BREATH || f == STARS) {
            printf("Mode %d distinct mean brightnesses on SW1: %u\n", f, levels);
            assert(levels >= 85 && levels <= QMAX + 1);
        }
    }
}

/* Host-only comparison fixture. Compile against either panel's App and BSP. */
#include <assert.h>
#include <stdio.h>
#include "panel/inspector.h"
extern uint32_t mock[256][8];
#include "keyboard.h"

/* Physical row/column indices; times in ms. */
static const struct {
    int press;
    unsigned matrix;
} actions[] = {
    {280, 1u << 4},  {680, 1u << 14}, {1000, 1u << 4},  {1260, 1u << 4}, {1950, (1u << 16) | (1u << 2)},
    {2900, 1u << 8}, {3050, 1u << 9}, {3200, 1u << 10}, {3350, 1u << 11}};

int main(void) {
    memset(mock, 255, sizeof mock);
    Pad_Init();
    touch.cal = 3;
    Keys_Reset();
    Keys_Consume();
    assert(Studio_Fx(RIPPLE, 0));
    touch.paint = 5;
    RgbQ3 values[17] = {0};
    /* Run the switch-on preview to completion before the measured sequence. */
    for (int t = 0; t < 2000; t++) {
        Pad_Tick(t);
        Pad_Colors(values);
    }
    unsigned hits = 0;
    for (int t = 0; t < 5200; t++) {
        unsigned m = 0;
        for (unsigned j = 0; j < sizeof actions / sizeof *actions; j++)
            if (t >= actions[j].press && t < actions[j].press + 100)
                m |= actions[j].matrix;
        Keys_Sample(m);
        unsigned p = Keys_Consume();
        if (p) {
            Pad_Keys(p);
            hits += __builtin_popcount(p);
        }
        Pad_Tick(2000 + t);
        Pad_Colors(values);
        if (t % 40 == 0) {
            printf("%d %u", t, m);
            for (int i = 0; i < 17; i++) {
                RgbQ3 c = values[i];
                assert(q3_valid(c));
                /* Legacy comparison plot expects each channel on a 0..240 scale. */
                printf(" %02x%02x%02x", (c.g * 240u + QMAX / 2) / QMAX, (c.r * 240u + QMAX / 2) / QMAX,
                       (c.b * 240u + QMAX / 2) / QMAX);
            }
            puts("");
        }
    }
    assert(hits == 10);
    return 0;
}

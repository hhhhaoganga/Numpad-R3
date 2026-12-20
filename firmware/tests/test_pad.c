#include "panel_fixture.h"

int main(void) {
    memset(mock, 255, sizeof mock);
    Pad_Init();
    release();
    assert(touch.cal == 0);
    tap(26, 28);
    tap(213, 28);
    tap(26, 291);
    assert(panel.saved && touch.cal == 3);
    Pad_Init();
    release();
    assert(touch.cal == 3 && panel.saved && panel.page == HOME);
    preview("build/home.raw");
    tap(100, 75);
    assert(panel.page == FX && panel.on && panel.fx == WAVE);
    preview("build/wave.raw");
    RgbQ3 buf[17];
    for (int k = 0; k < 8; k++) {
        assert(panel.fx == k);
        if (k == 5) {
            tap(195, 199);
            assert(panel.origin == 16);
            preview("build/ripple.raw");
        }
        unsigned changes = 0, lit = 0, last = 0;
        for (int t = 0; t < 360; t++) {
            Pad_Tick(ms += 25);
            if (!Pad_Colors(buf))
                continue;
            unsigned sum = 0;
            for (int i = 0; i < 17; i++) {
                RgbQ3 v = buf[i];
                assert(q3_valid(v));
                sum = ((sum * 33 + v.g) * 33 + v.r) * 33 + v.b;
                if (q3_sum(v))
                    lit++;
            }
            changes += sum != last;
            last = sum;
        }
        printf("fx %d changed %u lit samples %u\n", k, changes, lit);
        assert(lit > 0 && (k == 7 || changes > 3));
        tap(205, 65);
    }
    tap(190, 290);
    assert(panel.showcase);
    Pad_Tick(ms += 4450);
    assert(panel.fx == WHEEL);
    tap(30, 290);
    assert(!panel.on);
    tap(27, 21);
    tap(43, 140);
    assert(Pad_IsCalculator());
    preview("build/calc_start.raw");
    int sequence[] = {11, 12, 15, 8, 2, 4, 16}; /* 12.5 x 7 = */
    for (unsigned i = 0; i < sizeof sequence / sizeof *sequence; i++)
        Pad_Keys(1u << sequence[i]);
    assert(!strcmp(calc.value, "87.5") && calc.result);
    preview("build/calc.raw");
    tap(60, 224);
    assert(!strcmp(calc.value, "0"));
    Pad_Keys(1u << 11);
    Pad_Keys(1u << 12);
    tap(160, 225);
    assert(!strcmp(calc.value, "1"));
    tap(31, 284);
    assert(!strcmp(calc.value, "-1"));
    Pad_Keys(1u << 10);
    Pad_Keys(1u << 13);
    tap(170, 285);
    assert(!strcmp(calc.value, "2"));
    const uint8_t stats[] = {16, 4, 73, 23, 39};
    assert(Studio_PC(stats, ms));
    tap(26, 20);
    tap(161, 134);
    assert(panel.page == PC && !Pad_IsCalculator());
    preview("build/pc.raw");
    Pad_Tick(ms += 6100);
    assert(!panel.has_pc);
    tap(26, 20);
    tap(160, 221);
    assert(panel.page == CREST);
    preview("build/badge.raw");
    tap(27, 21);
    tap(45, 230);
    assert(panel.page == PET);
    tap(47, 290);
    assert(pet.pal.food == 100);
    tap(120, 289);
    assert(pet.pal.water == 93);
    tap(210, 120);
    assert(pet.which == 1 && pet.pal.food == 100 && pet.pal.xp == 70);
    preview("build/pet.raw");
    mock[1][0] = 5;
    Pad_Init();
    assert(touch.cal == 3);
    mock[0][3] ^= 1;
    Pad_Init();
    assert(!touch.cal);
    puts("PASS: journal reboot/corruption, controls, calculator, PC timeout, 8 bounded effects, menus and "
         "pet");
    return 0;
}

#include "panel_fixture.h"

static void valid(void) {
    RgbQ3 colors[17];
    touch.changed = true;
    assert(Pad_Colors(colors));
    for (int i = 0; i < 17; i++) {
        assert(q3_valid(colors[i]));
        for (unsigned k = 0; k < PHASES; k++) {
            uint32_t led = q3_word(colors[i], k, i);
            assert((led >> 16) + ((led >> 8) & 255u) + (led & 255u) <= rgb_budget(panel.limit));
        }
    }
}

int main(void) {
    memset(mock, 255, sizeof mock);
    Pad_Init();
    release();
    tap(26, 28);
    tap(213, 28);
    tap(26, 291);
    assert(touch.cal == 3);
    assert(Studio_Fx(RIPPLE, ms));
    wave_reset();
    panel.last = ms;
    Pad_Keys(1);
    Pad_Tick(ms += 240);
    RgbQ3 old = pixel(1);
    assert(q3_sum(old));
    Pad_Keys(1 << 16);
    RgbQ3 seen = pixel(1);
    assert(waveCount == 2 && seen.g == old.g && seen.r == old.r && seen.b == old.b && q3_sum(pixel(16)));
    Pad_Tick(ms += 90);
    Pad_Keys(1);
    assert(waveCount == 3);
    Pad_Keys(0x1ffff);
    assert(waveCount == 20);
    valid();
    for (int i = 0; i < 320; i++) {
        Pad_Keys(1u << (i % 17));
        Pad_Tick(ms += 9);
        assert(waveCount <= RINGS);
        valid();
    }
    assert(waveCount == RINGS);
    uint8_t batch[32] = {0};
    assert(Studio_Waves(0, 0, batch));
    assert(batch[8] == 12 && batch[9] == 128);
    uint8_t seq = batch[7];
    for (unsigned j = 1; j < 12; j++)
        assert(Studio_Waves(j, seq, batch));
    assert(!Studio_Waves(12, seq, batch));
    assert(!Studio_Waves(1, seq + 1, batch));
    Pad_Tick(ms += 1600);
    assert(waveCount == 0);
    /* Twenty presses/s on the slowest setting. The oldest ripple survives. */
    assert(Studio_Set(2, 25));
    panel.clock = UINT32_MAX - 250u;
    for (int j = 0; j < 124; j++) {
        Pad_Keys(1u << (j % 17));
        Pad_Tick(ms += 50);
        valid();
    }
    assert(waveCount == 124 && waves[0].key == 0 && panel.clock - waves[0].born == 1550u);
    assert(Studio_Set(2, 100));
    Pad_Tick(ms += 1600);
    assert(waveCount == 0);
    for (int i = 0; i < 17; i++)
        assert(!q3_sum(pixel(i)));
    assert(!Studio_Set(1, 31) && !Studio_Set(1, 0) && !Studio_Set(3, 7) && !Studio_Set(2, 201) &&
           !Studio_Set(0, 6));
    assert(Studio_Set(1, 17) && Studio_Set(2, 135) && Studio_Set(3, 4));
    assert(panel.limit == 17 && panel.rate == 135 && touch.paint == 4);
    assert(Studio_Set(0, PC));
    uint8_t frame[] = {30, 10, 82, 18, 52, 0, 26, 12, 19, 0, 0, 0, 0};
    for (int i = 0; i < 63; i++) {
        frame[0] = 13 + hash32(i) % 56;
        frame[1] = 5 + hash32(i / 3) % 30;
        frame[2] = 66 + i / 5;
        frame[5] = i % 60;
        unsigned down = 120 + hash32(i) % 800 + (i % 13 == 0 ? 3000 : 0),
                 up = 40 + hash32(i) % 180 + (i % 17 == 0 ? 1200 : 0);
        frame[9] = down;
        frame[10] = down >> 8;
        frame[11] = up;
        frame[12] = up >> 8;
        assert(Studio_Metrics(frame, ms += 1000));
    }
    assert(chart.count == 60);
    preview("build/pc-v2.raw");
    uint8_t t[32] = {0};
    assert(Studio_Chunk(0, 0, t));
    assert(t[8] == 20);
    assert(!Studio_Chunk(1, t[7] + 1, t));
    for (int j = 1; j < 20; j++) {
        assert(Studio_Chunk(j, t[7], t));
    }
    assert(!Studio_Chunk(20, t[7], t));
    frame[7] = 13;
    assert(!Studio_Metrics(frame, ms));
    Pad_Tick(ms += 6001);
    assert(!chart.count && !panel.has_pc);
    preview("build/pc-idle.raw");
    puts("PASS: parallel/retriggered/chord ripple, peak bound, decay, tuning, history, chunk guard and "
         "timeout");
    return 0;
}
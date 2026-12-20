#include "panel/effects/effect.h"
uint8_t waveCount, waveRev;
#if R3_EFFECT_MASK & 32
static int dist16(int x, int y) {
    int m = 0, n = (x * x + y * y) * 64;
    while ((m + 1) * (m + 1) <= n)
        m++;
    return m;
}

/* Independent wavefronts in animation time. Near simultaneous presses share
 * neither an origin nor a timer, including retriggers of the same switch. */
/* 6.2 seconds at 25% speed, including 20 strikes/s without eviction. */
#include "panel/effects/ripple.h"
Wavefront waves[RINGS];
static uint8_t distances[17][17];

void wave_reset(void) {
    waveCount = 0;
    waveRev++;
}

void wave_start(int key) {
    if ((unsigned)key >= 17u)
        return;
    if (waveCount == RINGS) {
        memmove(waves, waves + 1, (RINGS - 1) * sizeof waves[0]);
        waveCount--;
    }
    waves[waveCount].born = panel.clock;
    waves[waveCount++].key = (uint8_t)key;
    panel.origin = key;
    panel.ring = panel.clock;
    touch.changed = true;
    waveRev++;
}

void wave_prune(void) {
    unsigned n = 0;
    while (n < waveCount && panel.clock - waves[n].born > 1550u)
        n++;
    if (n) {
        waveCount -= n;
        memmove(waves, waves + n, waveCount * sizeof waves[0]);
        touch.changed = true;
        waveRev++;
    }
}

static RgbQ3 wave_pixel(int i, int selected, int level) {
    /* Screen-blend the envelopes for brightness. Blend the radial phase too:
       a near tie at a crossing must not toggle between two distinct hues.
       Max radius is 80, sum weight <= 128*1024; 32-bit accumulators suffice. */
    int unlit = 1024, weight = 0, radius = 0;
    for (unsigned j = 0; j < waveCount; j++) {
        unsigned age = panel.clock - waves[j].born;
        if (age > 1550u)
            continue;
        int r = distances[waves[j].key][i], delta = norm((int)(age / 15) - r);
        if (delta >= 24)
            continue;
        int v = ease(24 - delta, 24);
        unlit = (unlit * (1024 - v) + 512) >> 10;
        weight += v;
        radius += r * v;
    }
    if (!weight)
        return (RgbQ3){0};
    return hue(selected + (5 * radius + weight / 2) / weight, (level * (1024 - unlit) + 512) >> 10);
}

void wave_init(void) {
    wave_reset();
    for (int i = 0; i < 17; i++)
        for (int j = 0; j < 17; j++)
            distances[i][j] = dist16(xpos(i) - xpos(j), ypos(i) - ypos(j));
}

RgbQ3 Fx_Ripple(EffectFrame frame) {
    return wave_pixel(frame.index, frame.base, frame.level);
}

bool Studio_Waves(uint8_t index, uint8_t id, uint8_t *tx) {
    static uint8_t data[((1 + 2 * RINGS + 22) / 23) * 23], serial, count;
    if (!index) {
        serial++;
        memset(data, 0, sizeof data);
        data[0] = waveCount;
        for (unsigned i = 0; i < waveCount; i++) {
            uint32_t age = panel.clock - waves[i].born;
            data[1 + 2 * i] = waves[i].key;
            data[2 + 2 * i] = age > 1550u ? 156 : age / 10;
        }
        count = (1 + 2 * waveCount + 22) / 23;
    } else if (id != serial || index >= count)
        return false;
    tx[7] = serial;
    tx[8] = count;
    memcpy(tx + 9, data + 23 * index, 23);
    return true;
}

#else
void wave_init(void) {}

void wave_reset(void) {}

void wave_start(int key) {
    (void)key;
}

void wave_prune(void) {}

bool Studio_Waves(uint8_t i, uint8_t id, uint8_t *out) {
    (void)i;
    (void)id;
    (void)out;
    return false;
}
#endif

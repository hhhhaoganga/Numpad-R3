#include "panel/effects/effect.h"

int xpos(int i) {
    return 2 * keys[i].x + keys[i].w - 1;
}

int ypos(int i) {
    return 2 * keys[i].y + keys[i].h - 1;
}

unsigned hash32(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

int clamp(int x, int cap) {
    return x < 0 ? 0 : (x > cap ? cap : x);
}

/* 0..1024 smoothstep with zero slope at either end. Retain fractional
   brightness up to the final paired channel allocation. */
int ease(int x, int span) {
    int u = clamp(x, span) * 1024 / span;
    return (u * u * (3072 - 2 * u) + 524288) / 1048576;
}

RgbQ3 hue(int phase, int level) {
    unsigned h = (unsigned)(phase + 768 * 16) % 768u;
    int v = clamp(level, QMAX), b = ((h & 255) * v + 128) / 256, a0 = v - b;
    if (h < 256)
        return (RgbQ3){.r = a0, .g = b};
    if (h < 512)
        return (RgbQ3){.g = a0, .b = b};
    return (RgbQ3){.b = a0, .r = b};
}

static const EffectRenderer renderers[EFFECTS] = {
#if R3_EFFECT_MASK & 1
    [WAVE] = Fx_Wave,
#endif
#if R3_EFFECT_MASK & 2
    [WHEEL] = Fx_Wheel,
#endif
#if R3_EFFECT_MASK & 4
    [BREATH] = Fx_Breath,
#endif
#if R3_EFFECT_MASK & 8
    [STARS] = Fx_Stars,
#endif
#if R3_EFFECT_MASK & 16
    [SCAN] = Fx_Scan,
#endif
#if R3_EFFECT_MASK & 32
    [RIPPLE] = Fx_Ripple,
#endif
#if R3_EFFECT_MASK & 64
    [RAIN] = Fx_Rain,
#endif
#if R3_EFFECT_MASK & 128
    [STATIC_COLOR] = Fx_Solid,
#endif
};
RgbQ3 pixel(int i) {
    EffectFrame frame = {xpos(i),
                         ypos(i),
                         i,
                         PHASES * rgb_budget(panel.limit),
                         128 * (touch.paint - 1),
                         (panel.clock / 5) % 768,
                         panel.clock};
    return renderers[panel.fx](frame);
}

void Light_Init(void) {
    wave_init();
}

void select_fx(int n) {
    if (!Effect_Allowed(n))
        return;
    panel.fx = n;
    panel.on = true;
    panel.clock = panel.frac = panel.ring = 0;
    panel.origin = 8;
    wave_reset();
    if (panel.fx == RIPPLE)
        wave_start(8);
    touch.changed = true;
    Pad_Refresh();
}

void Light_Tick(uint32_t now) {
    uint32_t dt = now - panel.last;
    if (dt < 8)
        return;
    panel.last = now;
    if (!panel.on)
        return;
    panel.frac += dt * panel.rate;
    panel.clock += panel.frac / 100;
    panel.frac %= 100;
    if (panel.showcase && (int32_t)(now - panel.advance) >= 0) {
        select_fx(Effect_Step(panel.fx, 1));
        panel.advance = now + 4400;
    }
    if (panel.showcase && panel.fx == RIPPLE && panel.clock - panel.ring > 1500) {
        wave_start((panel.origin + 6) % 17);
        if (panel.page == FX)
            dirty(97, 262);
    }
    if (panel.fx == RIPPLE) {
        if (waveCount)
            touch.changed = true;
        wave_prune();
    } else if (panel.fx != STATIC_COLOR)
        touch.changed = true;
}

void Studio_Report(uint8_t *tx) {
    tx[7] = panel.page;
    tx[8] = panel.fx;
    tx[9] = panel.on;
    tx[10] = panel.showcase;
    tx[11] = panel.saved;
    tx[12] = touch.cal;
    tx[13] = panel.speed;
    tx[14] = panel.limit;
    memcpy(tx + 15, &panel.frames, 4);
    memcpy(tx + 19, panel.pc, 5);
    tx[24] = panel.origin;
    tx[25] = touch.paint;
    tx[26] = 2;
    tx[27] = panel.rate;
    tx[28] = chartRev;
    tx[29] = waveRev;
    tx[30] = 0x53;
    tx[31] = 1;
}

bool Studio_Fx(uint8_t n, uint32_t now) {
    if (n > 9 || (n < 8 && !Effect_Allowed(n)))
        return false;
    panel.showcase = false;
    if (n == 9) {
        panel.on = false;
        touch.changed = true;
        Pad_Refresh();
        return true;
    }
    select_fx(n == 8 ? Effect_Step(-1, 1) : n);
    panel.showcase = n == 8;
    panel.advance = now + 4400;
    return true;
}

/* Independent field writes avoid overwriting a simultaneous touch change. */
bool Studio_Set(uint8_t field, uint8_t n) {
    switch (field) {
    case 0:
        if (!Modules_Allowed(n) || touch.cal < 3)
            return false;
        open_page(n);
        return true;
    case 1:
        if (!n || n > SLIDER_MAX)
            return false;
        panel.limit = n;
        panel.brightness = n < 7 ? 0 : n < 21 ? 1 : 2;
        break;
    case 2:
        if (n < 25 || n > 200)
            return false;
        panel.rate = n;
        panel.speed = n < 75 ? 0 : n < 150 ? 1 : 2;
        break;
    case 3:
        if (n < 1 || n > 6)
            return false;
        touch.paint = n;
        break;
    default:
        return false;
    }
    if (panel.fx == RIPPLE && panel.on && field != 2)
        wave_start(panel.origin);
    touch.changed = true;
    if (panel.page == FX)
        Pad_Refresh();
    return true;
}

bool Pad_Colors(RgbQ3 *grb) {
    if (!touch.changed)
        return false;
    for (int i = 0; i < 17; ++i)
        grb[i] = panel.on ? pixel(i) : (RgbQ3){0};
    ++panel.frames;
    touch.changed = false;
    return true;
}

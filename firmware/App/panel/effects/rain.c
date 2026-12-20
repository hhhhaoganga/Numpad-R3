#include "panel/effects/effect.h"
#if R3_EFFECT_MASK & 64
RgbQ3 Fx_Rain(EffectFrame frame) {
    int phase = frame.phase, env = 1024;
    int u =
        ((int)((frame.time / (10 + frame.x % 3) + hash32(frame.x + 8) % 244) % 244)) - 28 - frame.y * 16;
    env = u < 0 ? ease(18 + u, 18) : ease(90 - u, 90);
    phase = frame.base + u * 2;
    return hue(phase, (frame.level * env + 512) / 1024);
}
#endif

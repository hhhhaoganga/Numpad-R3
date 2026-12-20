#include "panel/effects/effect.h"
#if R3_EFFECT_MASK & 8
RgbQ3 Fx_Stars(EffectFrame frame) {
    int phase = frame.phase, env = 1024;
    unsigned f = frame.time + hash32(frame.index + 27) % 2900;
    unsigned h = hash32(f / 2900 + 137 * frame.index);
    int u = norm((int)(f % 2900) - 1400);
    env = ease(1090 - u, 1090);
    phase = h % 768 + frame.base;
    return hue(phase, (frame.level * env + 512) / 1024);
}
#endif

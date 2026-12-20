#include "panel/effects/effect.h"
#if R3_EFFECT_MASK & 16
RgbQ3 Fx_Scan(EffectFrame frame) {
    int phase = frame.phase, env = 1024;
    int u = norm((int)((frame.time / 17) % 240) - 120) - 12;
    env = ease(47 - norm(frame.x * 16 - u), 47);
    phase = frame.base + 6 * frame.y;
    return hue(phase, (frame.level * env + 512) / 1024);
}
#endif

#include "panel/effects/effect.h"
#if R3_EFFECT_MASK & 2
RgbQ3 Fx_Wheel(EffectFrame frame) {
    int phase = frame.phase, env = 1024;

    int dx = frame.x - 3, dy = frame.y - 4, m = norm(dx) + norm(dy);
    int q = m ? 192 * norm(dy) / m : 0;
    if (dx < 0)
        q = 384 - q;
    if (dy < 0)
        q = 768 - q;
    phase += q + frame.base;
    return hue(phase, (frame.level * env + 512) / 1024);
}
#endif

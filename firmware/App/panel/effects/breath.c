#include "panel/effects/effect.h"
#if R3_EFFECT_MASK & 4
RgbQ3 Fx_Breath(EffectFrame frame) {
    int phase = frame.phase, env = 1024;
    env = ease(1600 - norm((int)(frame.time % 3200) - 1600), 1600);
    phase = frame.base;
    return hue(phase, (frame.level * env + 512) / 1024);
}
#endif

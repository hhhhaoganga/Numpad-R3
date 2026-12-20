#include "panel/effects/effect.h"
#if R3_EFFECT_MASK & 1
RgbQ3 Fx_Wave(EffectFrame frame) {
    int phase = frame.phase, env = 1024;
    phase = 768 - phase + 76 * frame.x + 18 * frame.y + frame.base;
    return hue(phase, (frame.level * env + 512) / 1024);
}
#endif

#include "panel/effects/effect.h"
#if R3_EFFECT_MASK & 128
RgbQ3 Fx_Solid(EffectFrame frame) {
    return hue(frame.base, frame.level);
}
#endif

/* Compile the same rendering functions as the Cortex-M4. The on-wire snapshot
 * has no pointers, and all glyph/colour indexes are checked before rendering. */
#include "panel/preview.h"
#include "cal_store.h"
#include <stdbool.h>

bool Cal_Load(uint16_t p[6]) {
    (void)p;
    return false;
}

bool Cal_Append(const uint16_t p[6]) {
    (void)p;
    return false;
}

__declspec(dllexport) int Paint(const uint8_t *data, int length, uint32_t *pixels) {
    return Panel_RenderSnapshot(data, length, pixels);
}

__declspec(dllexport) void LocalSample(const uint8_t *sample, int reset) {
    if (sample)
        Panel_PushLocalSample(sample, reset);
}

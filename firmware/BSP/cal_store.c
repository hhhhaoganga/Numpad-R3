#include "cal_store.h"
#include <string.h>

/* Append-only calibration journal in the last 8 KiB of reserved sector 7.
   No sector erase. The last word is the commit marker, written after payload. */
enum { SLOTS = 256, MAGIC = 0x33544143u, BASE = 0x0807e000u };
#ifdef HOST_TEST
uint32_t mock[SLOTS][8];
#define SLOT(i) (mock[i])
#else
#include "main.h"
#define SLOT(i) ((const volatile uint32_t *)(BASE + 32u * (i)))
#endif
static uint32_t checksum(const uint32_t *w) {
    uint32_t c = 0x8312u;
    for (int i = 0; i < 6; i++)
        c = (c * 65599u) ^ w[i];
    return c;
}

static bool good(const uint32_t *w) {
    for (int i = 0; i < 6; i++)
        if (w[i] < 40 || w[i] > 4055)
            return false;
    int x = (int)w[2] - w[0], y = (int)w[3] - w[1], u = (int)w[4] - w[0], v = (int)w[5] - w[1];
    int area = x * v - y * u;
    return area > 900000 || area < -900000;
}

bool Cal_Load(uint16_t p[6]) {
    for (int i = SLOTS - 1; i >= 0; --i) {
        if (SLOT(i)[7] != MAGIC)
            continue;
        uint32_t w[7];
        for (int j = 0; j < 7; j++)
            w[j] = SLOT(i)[j];
        if (w[6] != checksum(w) || !good(w))
            continue;
        for (int j = 0; j < 6; j++)
            p[j] = w[j];
        return true;
    }
    return false;
}

bool Cal_Append(const uint16_t p[6]) {
    uint32_t w[8];
    for (int j = 0; j < 6; j++)
        w[j] = p[j];
    if (!good(w))
        return false;
    uint16_t prev[6];
    if (Cal_Load(prev) && !memcmp(prev, p, sizeof prev))
        return true;
    w[6] = checksum(w);
    w[7] = MAGIC;
    int i = 0;
    for (int k = 0; k < SLOTS; k++)
        for (int j = 0; j < 8; j++)
            if (SLOT(k)[j] != UINT32_MAX)
                i = k + 1;
    if (i == SLOTS)
        return false;
#ifdef HOST_TEST
    memcpy(mock[i], w, sizeof w);
#else
    if (HAL_FLASH_Unlock() != HAL_OK)
        return false;
    bool ok = true;
    for (int j = 0; j < 8; j++) {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, BASE + 32u * i + 4u * j, w[j]) != HAL_OK) {
            ok = false;
            break;
        }
    }
    HAL_FLASH_Lock();
    if (FLASH->ACR & FLASH_ACR_DCEN) {
        __HAL_FLASH_DATA_CACHE_DISABLE();
        __HAL_FLASH_DATA_CACHE_RESET();
        __HAL_FLASH_DATA_CACHE_ENABLE();
    }
    if (!ok)
        return false;
#endif
    return Cal_Load(prev) && !memcmp(prev, p, sizeof prev);
}

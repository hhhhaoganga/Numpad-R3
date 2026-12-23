#pragma once
#include "display.h"
/* Input is one full RGB565 strip, in display wire order. */
void Delta_Reset(void);
uint32_t Delta_Compare(unsigned y, const uint8_t *strip);
unsigned Delta_Span(uint32_t *changed, unsigned *x);
void Delta_Pack(uint8_t *out, const uint8_t *strip, unsigned x, unsigned width);

// 不增加帧缓冲。整行交出所有权，局部窗口拷到另一块；同一行剩余脏区仍可继续发送。
typedef struct {
    _Alignas(4) uint8_t rows[2][2 * LCD_WIDTH * LCD_ROWS];
    unsigned back;
} LcdStrips;

static inline uint8_t *Delta_Submit(LcdStrips *pair, const uint8_t *src, unsigned x, unsigned width) {
    if (src == pair->rows[pair->back] && width == LCD_WIDTH) {
        pair->back ^= 1;
        return pair->rows[pair->back ^ 1];
    }
    uint8_t *tx = pair->rows[pair->back ^ 1];
    Delta_Pack(tx, src, x, width);
    return tx;
}

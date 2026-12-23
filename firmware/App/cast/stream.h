#pragma once
#include "cast_wire.h"
#include <stdint.h>
#include <stdbool.h>

// 流不依赖 USB 包边界。输入暂存一条，输出使用已有 240×8 行缓冲，按屏幕线序排列。
enum {
    CAST_STRIP = CAST_WIDTH * CAST_TILE * 2,
    CAST_COLS = CAST_WIDTH / CAST_TILE,
    CAST_ROWS = CAST_HEIGHT / CAST_TILE
};

typedef struct {
    uint32_t frame;
    uint16_t session, remaining, nextTile, used, need;
    uint8_t x, y, width, mode, stage;
    uint8_t bytes[CAST_STRIP];
} CastStream;

typedef enum { CAST_MORE, CAST_RECT, CAST_LAST, CAST_INVALID } CastResult;

void Cast_Begin(CastStream *s, uint16_t session);
// 到完整矩形即返回；调用方保留未消费的尾巴，完成最后一次 DMA 后才能确认该帧。
CastResult Cast_Feed(CastStream *s, const uint8_t *input, unsigned count, unsigned *consumed,
                     uint8_t *strip);

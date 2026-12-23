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
    uint8_t x, y, width; // x、width 以像素计，y 以 8 行条带计
} CastSpan;

typedef struct {
    uint32_t frame;
    uint16_t session, remaining, nextTile, used, need;
    uint8_t x, y, width, mode, stage;
    CastSpan span; // 已解码的连续区域，与提前读到的下一条记录分开
    bool joining;
    uint8_t bytes[CAST_STRIP];
} CastStream;

typedef enum { CAST_MORE, CAST_RECT, CAST_LAST, CAST_INVALID } CastResult;

void Cast_Begin(CastStream *s, uint16_t session);
// 返回 CAST_RECT / CAST_LAST 时只提交 span，保留未消费的包尾；末条 DMA 完成才确认帧。
CastResult Cast_Feed(CastStream *s, const uint8_t *input, unsigned count, unsigned *consumed,
                     uint8_t *strip);

#include "cast/stream.h"
#include <string.h>

enum { FRAME, RECT, DATA, BROKEN };

_Static_assert(CAST_TILE == 8 && CAST_WIDTH == 240 && CAST_HEIGHT == 320, "R3D1 geometry");

static unsigned le16(const uint8_t *p) {
    return p[0] | ((unsigned)p[1] << 8);
}

static void expect(CastStream *s, unsigned stage, unsigned size) {
    s->stage = stage;
    s->used = 0;
    s->need = size;
}

void Cast_Begin(CastStream *s, uint16_t session) {
    s->session = session;
    s->frame = 0;
    s->joining = false;
    expect(s, FRAME, CAST_HEADER);
}

static bool frame_header(CastStream *s) {
    const uint8_t *p = s->bytes;
    uint32_t frame = le16(p + 6) | ((uint32_t)le16(p + 8) << 16);
    unsigned rects = le16(p + 10);
    if (!s->session || memcmp(p, "R3D1", 4) || le16(p + 4) != s->session || !frame ||
        frame != s->frame + 1 || !rects || rects > CAST_ROWS * CAST_COLS ||
        (frame == 1 && rects != CAST_ROWS))
        return false;
    s->frame = frame;
    s->remaining = rects;
    s->nextTile = 0;
    expect(s, RECT, CAST_RECORD);
    return true;
}

static bool rect_header(CastStream *s) {
    const uint8_t *p = s->bytes;
    unsigned col = p[0], row = p[1], w = p[2], mode = p[3], len = le16(p + 4);
    unsigned start = row * CAST_COLS + col;
    if (!w || col + w > CAST_COLS || row >= CAST_ROWS || start < s->nextTile || mode > CAST_RLE || !len ||
        len > w * CAST_TILE * CAST_TILE * 2 || (s->frame == 1 && (w != CAST_COLS || start != s->nextTile)))
        return false;
    s->nextTile = start + w;
    s->x = col * CAST_TILE;
    s->y = row; // tile index, not pixels
    s->width = w * CAST_TILE;
    s->mode = mode;
    expect(s, DATA, len);
    return true;
}

// 满 4 色的 2 bit 索引一定合法。半字节直接展开成两个 RGB565 像素，保持线上字节序。
// memcpy 长度为编译期常量，避免未对齐指针和别名假设（测试缓冲故意错位一字节）。
static void indexed4(uint8_t *out, const uint8_t *palette, const uint8_t *src, unsigned width) {
    uint8_t pairs[16][4];
    for (unsigned i = 0; i < 16; ++i) {
        memcpy(pairs[i], palette + 2 * (i >> 2), 2);
        memcpy(pairs[i] + 2, palette + 2 * (i & 3), 2);
    }
    for (unsigned y = 0; y < CAST_TILE; ++y) {
        uint8_t *row = out + 2 * y * CAST_WIDTH;
        for (unsigned x = 0; x < width; x += 4) {
            uint8_t ids = *src++;
            memcpy(row + 2 * x, pairs[ids >> 4], 4);
            memcpy(row + 2 * x + 4, pairs[ids & 15], 4);
        }
    }
}

static void indexed16(uint8_t *out, const uint8_t *palette, const uint8_t *src, unsigned width) {
    for (unsigned y = 0; y < CAST_TILE; ++y) {
        uint8_t *row = out + 2 * y * CAST_WIDTH;
        for (unsigned x = 0; x < width; x += 2) {
            uint8_t ids = *src++;
            memcpy(row + 2 * x, palette + 2 * (ids >> 4), 2);
            memcpy(row + 2 * x + 2, palette + 2 * (ids & 15), 2);
        }
    }
}

static bool decode(const CastStream *s, uint8_t *strip) {
    const uint8_t *p = s->bytes;
    unsigned n = s->need, pixels = s->width * CAST_TILE;
    unsigned bits = 0, colors = 0, run = 0, cursor = 0;
    if (s->mode == CAST_RAW) {
        if (n != 2 * pixels)
            return false;
        for (unsigned j = 0; j < CAST_TILE; ++j)
            memcpy(strip + 2 * (j * CAST_WIDTH + s->x), p + j * 2 * s->width, 2 * s->width);
        return true;
    }
    if (s->mode == CAST_FILL) {
        if (n != 2)
            return false;
        const uint8_t pair[] = {p[0], p[1], p[0], p[1]};
        for (unsigned j = 0; j < CAST_TILE; ++j) {
            uint8_t *out = strip + 2 * (j * CAST_WIDTH + s->x);
            for (unsigned i = 0; i < s->width; i += 2)
                memcpy(out + 2 * i, pair, 4);
        }
        return true;
    }
    if (s->mode == CAST_INDEXED) {
        colors = p[0];
        if (colors < 2 || colors > 16)
            return false;
        bits = colors <= 2 ? 1 : colors <= 4 ? 2 : 4;
        cursor = 1 + 2 * colors;
        if (n != cursor + pixels * bits / 8)
            return false;
        if (colors == 4 || colors == 16) {
            uint8_t *out = strip + 2 * s->x;
            if (colors == 4)
                indexed4(out, p + 1, p + cursor, s->width);
            else
                indexed16(out, p + 1, p + cursor, s->width);
            return true;
        }
    }
    // 仅在解码完整且长度吻合时提交 Display_Start；非法数据绝不送到 LCD。
    const uint8_t *color = p;
    unsigned shift = 8 - bits;
    for (unsigned j = 0; j < CAST_TILE; ++j) {
        uint8_t *out = strip + 2 * (j * CAST_WIDTH + s->x);
        for (unsigned i = 0; i < s->width; ++i) {
            if (s->mode == CAST_RLE) {
                if (!run) {
                    if (cursor + 3 > n || !p[cursor])
                        return false;
                    run = p[cursor];
                    color = p + cursor + 1;
                    cursor += 3;
                }
                --run;
            } else if (s->mode == CAST_INDEXED) {
                unsigned id = (p[cursor] >> shift) & ((1u << bits) - 1);
                if (id >= colors)
                    return false;
                color = p + 1 + 2 * id;
                if (!shift) {
                    shift = 8;
                    ++cursor;
                }
                shift -= bits;
            }
            *out++ = color[0];
            *out++ = color[1];
        }
    }
    return s->mode != CAST_RLE || (!run && cursor == n);
}

CastResult Cast_Feed(CastStream *s, const uint8_t *input, unsigned count, unsigned *consumed,
                     uint8_t *strip) {
    *consumed = 0;
    if (s->stage == BROKEN || !s->need)
        return CAST_INVALID;
    while (*consumed < count) {
        unsigned take = s->need - s->used;
        if (take > count - *consumed)
            take = count - *consumed;
        memcpy(s->bytes + s->used, input + *consumed, take);
        *consumed += take;
        s->used += take;
        if (s->used != s->need)
            return CAST_MORE;
        if (s->stage == FRAME && frame_header(s))
            continue;
        if (s->stage == RECT && rect_header(s)) {
            // 只提前取头。若跨行或中间有空白，先提交旧区域，下一次从新记录的数据开始。
            if (s->joining && (s->y != s->span.y || s->x != s->span.x + s->span.width)) {
                s->joining = false;
                return CAST_RECT;
            }
            continue;
        }
        if (s->stage == DATA && decode(s, strip)) {
            if (s->joining)
                s->span.width += s->width;
            else
                s->span = (CastSpan){s->x, s->y, s->width};
            --s->remaining;
            s->joining = s->remaining && s->x + s->width < CAST_WIDTH;
            if (!s->remaining) {
                expect(s, FRAME, CAST_HEADER);
                return CAST_LAST;
            }
            expect(s, RECT, CAST_RECORD);
            if (!s->joining)
                return CAST_RECT;
            continue;
        }
        s->stage = BROKEN;
        return CAST_INVALID;
    }
    return CAST_MORE;
}

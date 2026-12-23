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
    if (s->mode == CAST_FILL && n != 2)
        return false;
    if (s->mode == CAST_INDEXED) {
        colors = p[0];
        if (colors < 2 || colors > 16)
            return false;
        bits = colors <= 2 ? 1 : colors <= 4 ? 2 : 4;
        cursor = 1 + 2 * colors;
        if (n != cursor + pixels * bits / 8)
            return false;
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
        if (s->stage == RECT && rect_header(s))
            continue;
        if (s->stage == DATA && decode(s, strip)) {
            if (--s->remaining) {
                expect(s, RECT, CAST_RECORD);
                return CAST_RECT;
            }
            expect(s, FRAME, CAST_HEADER);
            return CAST_LAST;
        }
        s->stage = BROKEN;
        return CAST_INVALID;
    }
    return CAST_MORE;
}

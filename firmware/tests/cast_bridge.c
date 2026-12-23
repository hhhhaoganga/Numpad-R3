#include "cast/stream.h"
#include <assert.h>
#include <string.h>

// C# 测试传入实际编码结果；屏幕副本和哨兵只存在于 PC 测试 DLL。
static CastStream stream;
static uint8_t guarded[CAST_STRIP + 2];
static uint8_t screen[CAST_WIDTH * CAST_HEIGHT * 2];
static uint32_t last;

__declspec(dllexport) void Begin(uint16_t session) {
    Cast_Begin(&stream, session);
    memset(screen, 0x5a, sizeof screen);
    memset(guarded, 0xa5, sizeof guarded);
    last = 0;
}

__declspec(dllexport) int Feed(const uint8_t *data, unsigned size, unsigned chunk) {
    assert(chunk);
    while (size) {
        unsigned used;
        CastResult r = Cast_Feed(&stream, data, size < chunk ? size : chunk, &used, guarded + 1);
        assert(guarded[0] == 0xa5 && guarded[CAST_STRIP + 1] == 0xa5);
        if (r == CAST_INVALID)
            return -1;
        assert(used && used <= size);
        data += used;
        size -= used;
        if (r == CAST_RECT || r == CAST_LAST) {
            CastSpan span = stream.span;
            assert(span.y < CAST_ROWS && span.x + span.width <= CAST_WIDTH && span.width);
            for (int i = 0; i < (int)CAST_TILE; i++) {
                unsigned offset = 2 * (i * CAST_WIDTH + span.x);
                memcpy(screen + CAST_STRIP * span.y + offset, guarded + 1 + offset, 2 * span.width);
            }
        }
        if (r == CAST_LAST)
            last = stream.frame;
    }
    return (int)last;
}

__declspec(dllexport) void CopyScreen(uint8_t *out) {
    memcpy(out, screen, sizeof screen);
}

#include "cast/link.h"
#include "cast/stream.h"
#include "display.h"
#ifndef HOST_TEST
#include "stm32f4xx.h"
#endif

_Static_assert(CAST_WIDTH == LCD_WIDTH && CAST_HEIGHT == LCD_HEIGHT && CAST_TILE == LCD_ROWS,
               "LCD geometry");
static uint32_t generation;
static CastStream decoder;
static uint8_t packet[CAST_PACKET];
static unsigned offset, count, contacts;
static bool active, waiting;
static CastResult pending;

bool Cast_Active(void) {
    return active;
}

void Cast_Touch(bool down) {
    contacts = down ? contacts + 1 : 0;
    if (contacts >= 3)
        CastUsb_Stop(CAST_LOCAL_EXIT);
}

// 只在前台解码。最后一条 DMA 完成才 ACK；发送者收到 ACK 后才更新差分基准。
bool Cast_Service(uint32_t now, bool allowed, uint8_t *strip, uint32_t *frames, bool *owned) {
    if (!allowed)
        CastUsb_Stop(CAST_LOCAL_EXIT);
    uint16_t session;
    uint32_t gen = CastUsb_Poll(now, &session);
    *owned = session != 0 && allowed;
    if (!*owned) {
        active = false;
        return true;
    }
    if (!active || generation != gen) {
        generation = gen;
        Cast_Begin(&decoder, session);
        active = true;
        offset = count = contacts = 0;
        pending = CAST_MORE;
        waiting = false;
    }
    if (waiting) {
        if (Display_Busy())
            return true;
        CastUsb_Ack(generation, decoder.frame);
        ++*frames;
        waiting = false;
    }
    // 每轮最多 4 包或一个连续窗口，DMA 忙时也可以在另一块缓冲里预解码。
    for (int i = 0; i < 4 && pending == CAST_MORE; ++i) {
        if (offset == count) {
            offset = 0;
            count = CastUsb_Take(generation, packet);
            if (!count) {
                // 无数据也无传输时让出内核，下一次 USB / 扫描中断即可唤醒。
#ifndef HOST_TEST
                if (!Display_Busy())
                    __WFI();
#endif
                return true;
            }
        }
        unsigned used;
        pending = Cast_Feed(&decoder, packet + offset, count - offset, &used, strip);
        offset += used;
        if (pending == CAST_INVALID) {
            CastUsb_Stop(CAST_INPUT_ERROR);
            return true;
        }
    }
    if (pending != CAST_MORE && !Display_Busy()) {
        CastSpan span = decoder.span;
        if (!Display_Start(span.y * CAST_TILE, span.x, span.width, strip)) {
            CastUsb_Stop(CAST_LCD_ERROR);
            return false;
        }
        waiting = pending == CAST_LAST;
        pending = CAST_MORE;
    }
    return true;
}

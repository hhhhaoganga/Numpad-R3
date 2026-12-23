#include "runtime.h"
#ifdef R3_CAST_LAB
#include "cast/link.h"
#endif
#include "irq_guard.h"
#include "matrix.h"
#include "keyboard.h"
#include "keymap.h"
#include "performance.h"
#include "display.h"
#include "lcd_delta.h"
#include "touch.h"
#include "rgb.h"
#include "panel.h"
#include "usb_device.h"
#include "usbd_customhid.h"
#include <string.h>

extern USBD_HandleTypeDef hUsbDeviceFS;
#include "usb/hid_transport.h"
#include "usb/commands.h"
#ifndef R3_CAST_LAB
static uint8_t strip[2 * LCD_WIDTH * LCD_ROWS];
#endif
static Page page;
static bool screen_ok, rgb_ok, last_strip;
static uint32_t frames, faults, last_sample, spans;
static unsigned strip_y;
static uint8_t pattern = RGB_HOLD;
static RgbQ3 leds[RGB_COUNT];

static void probe_lcd(void) {
    page.id = 0;
    screen_ok = Display_Init(&page.id);
    if (!screen_ok)
        ++faults;
    Touch_Init();
    Pad_Refresh();
    last_strip = false;
    spans = 0;
}

void Runtime_Init(void) {
    Map_Init();
    Pad_Init();
    Modules_Restore(Map_DisabledModules());
    rgb_ok = Rgb_Init();
    HAL_Delay(2);
    probe_lcd();
    Scan_TimerInit();
}

static void pack32(uint8_t *ptr, uint32_t n) {
    memcpy(ptr, &n, 4);
}

/* 委托可离线测试的协议核心；只有硬件命令才依赖 HAL。 */
static void handle_command(const uint8_t *rx, uint8_t *tx) {
    ReplyKind kind = Commands_Run(rx, tx, HAL_GetTick());
#ifdef R3_CAST_LAB
    // 保留 HID 的设备管理能力，显式切页、校准、重探和升级的优先级高于投屏。
    switch (rx[R3_FIELD_COMMAND]) {
    case R3_CMD_SET:
        if (rx[6] || tx[6])
            break;
        CastUsb_Stop(CAST_LOCAL_EXIT);
        break;
    case R3_CMD_SCREEN:
    case R3_CMD_CALIBRATE:
    case R3_CMD_REPROBE:
    case R3_CMD_DFU:
        CastUsb_Stop(CAST_LOCAL_EXIT);
        break;
    }
#endif
    if (kind == REPLY_CUSTOM)
        return;
    if (kind == REPLY_BOARD) {
        switch (rx[R3_FIELD_COMMAND]) {
        case R3_CMD_STATUS:
            break;
        case R3_CMD_ADC:
            Touch_Report(tx);
            return;
        case R3_CMD_TOUCH:
            Pad_Report(tx);
            tx[29] = Touch_Irq();
            return;
        case R3_CMD_CALIBRATE:
            if (memcmp(rx + 6, R3_TAG_CALIBRATE, 7))
                tx[6] = 1;
            else {
                page.bars = 0;
                Pad_Recalibrate();
            }
            break;
        case R3_CMD_LIGHT:
            if (rx[6] != RGB_OFF)
                tx[6] = 1;
            else
                Studio_Fx(9, HAL_GetTick());
            break;
        case R3_CMD_SCREEN:
            if (rx[6] > 1)
                tx[6] = 1;
            else {
                page.bars = rx[6];
                Pad_Refresh();
            }
            break;
        case R3_CMD_REPROBE:
            probe_lcd();
            break;
        case R3_CMD_DFU:
            if (memcmp(rx + 6, R3_TAG_DFU, 12) != 0)
                tx[6] = 1;
            else
                Studio_Fx(9, HAL_GetTick());
            break;
        default:
            tx[6] = 1;
        }
    }
    if (rx[R3_FIELD_COMMAND] == R3_CMD_SET && !rx[6] && !tx[6])
        page.bars = 0;
    tx[7] = Hid_Locks();
    tx[8] = pattern;
    tx[9] = page.bars;
    tx[10] = page.id;
    tx[11] = page.id >> 8;
    tx[12] = screen_ok;
    tx[13] = rgb_ok;
    tx[14] = HAL_RCC_GetSysClockFreq() / 1000000U;
    tx[15] = HAL_GPIO_ReadPin(T_IRQ_GPIO_Port, T_IRQ_Pin) == GPIO_PIN_RESET;
    pack32(tx + 16, HAL_GetTick());
    pack32(tx + 20, frames);
    pack32(tx + 24, Hid_LedEvents());
    pack32(tx + 28, faults);
}

// 按键优先；命令、触控、动画、灯光和显示均在前台推进。中断不跑界面逻辑。
void Runtime_Poll(void) {
    Hid_ServiceKeys(screen_ok && !page.bars && Pad_IsCalculator());
    Hid_ServiceCommands(handle_command);
    uint32_t now = HAL_GetTick();
    if (screen_ok && !Display_Service()) {
#ifdef R3_CAST_LAB
        CastUsb_Stop(CAST_LCD_ERROR);
#endif
        screen_ok = false;
        last_strip = false;
        spans = 0;
        ++faults;
    }
    // 最后一条已出队后，等待其全部窗口和 DMA 完成。新脏行属于下一批，不能吞掉本次计数。
    if (last_strip && !spans && !Display_Busy()) {
        last_strip = false;
        ++frames;
    }
    unsigned sample_ms = 7;
#ifdef R3_CAST_LAB
    // 投屏时只检测退出手势。空闲少占用共享时钟，检测到压力后仍以 7 ms 复核。
    static bool casting_touch;
    if (Cast_Active() && !casting_touch)
        sample_ms = 16;
#endif
    if (!page.bars && screen_ok && !Display_Busy() && now - last_sample >= sample_ms) {
        last_sample = now;
        uint16_t u = 0, v = 0;
        bool down = false;
        if (Touch_Poll(&down, &u, &v)) {
#ifdef R3_CAST_LAB
            casting_touch = Cast_Active() && down;
            if (Cast_Active())
                Cast_Touch(down);
            else
#endif
                Pad_Sample(down, down, u, v, now);
        }
    }
    Pad_Tick(now);
    if (rgb_ok && !Rgb_Service()) {
        ++faults;
        rgb_ok = false;
        Pad_Refresh();
    }
    /* Wait for USB configuration before starting the maximum preset.
       Blank on suspend; repaint the chosen effect (including solid) on resume. */
    static bool powered;
    bool configured = hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED;
    bool blank = powered && !configured;
    if (configured && !powered)
        Pad_RestoreLight();
    powered = configured;
    if (blank)
        memset(leds, 0, sizeof leds);
    if (rgb_ok && (blank || (configured && Pad_Colors(leds)))) {
        rgb_ok = Rgb_Show(leds);
        if (!rgb_ok) {
            ++faults;
            Pad_Refresh();
        }
        pattern = RGB_OFF;
        for (unsigned k = 0; k < RGB_COUNT; ++k)
            if (q3_sum(leds[k]))
                pattern = 8;
    }
#ifdef R3_CAST_LAB
    uint8_t *strip = Display_BackBuffer();
    bool owned, was_cast = Cast_Active();
    if (!Cast_Service(now, configured && screen_ok && !page.bars && Pad_CanCast(), strip, &frames,
                      &owned)) {
        screen_ok = false;
        ++faults;
    }
    if (owned) {
        // 已提交的 DMA 窗口有独立所有权，丢弃尚未发送的本地条带。
        spans = 0;
        last_strip = false;
        return;
    }
    if (was_cast) {
        Delta_Reset();
        Pad_EndCast();
    }
#endif
    /* DMA 发送时最多预绘下一条。期间到达的新变化重新标脏，不能丢失。 */
    if (screen_ok && !spans && !last_strip) {
        int row = Pad_NextRow();
        if (row >= 0) {
            last_strip = !Pad_HasDirtyRows();
            strip_y = (unsigned)row;
            page.usb = configured;
            page.locks = Hid_Locks();
            page.rgb = rgb_ok;
            Page_Render(strip, strip_y, &page);
            spans = Delta_Compare(strip_y, strip);
            if (!spans)
                return;
        }
    }
    if (spans && !Display_Busy()) {
        unsigned x = 0, width = Delta_Span(&spans, &x);
        if (!Display_Start(strip_y, x, width, strip)) {
            screen_ok = false;
            last_strip = false;
            spans = 0;
            ++faults;
        }
    } else if (!Display_Busy())
        __WFI();
    /* Sleeping unconditionally between a DMA completion and its service
       can cost a full SysTick on every small rectangle. */
}

#include "commands.h"
#include "irq_guard.h"
#include "panel.h"
#include "performance.h"
#include "keymap.h"
#include <string.h>

static void pack24(uint8_t *p, uint32_t v) {
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
}

/* 读写都回送现值。配置与改键共用同一版号，过期的 UI 不能覆盖新配置。 */
static uint8_t modules(const uint8_t *in, uint8_t *tx) {
    uint8_t result = 0;
    if (memcmp(in, R3_TAG_MODULES, 6) || in[6] > 1)
        return MAP_INVALID;
    if (in[6]) {
        const uint32_t value = in[7] | ((uint32_t)in[8] << 8) | ((uint32_t)in[9] << 16);
        if (!(value & 255u) || (value & ~Modules_Available()))
            result = MAP_INVALID;
        else {
            uint32_t disabled =
                (Map_DisabledModules() & ~Modules_Available()) | (Modules_Available() & ~value);
            result = Map_SaveModules(disabled, in[10] + 256u * in[11]);
            if (!result)
                Modules_Restore(Map_DisabledModules());
        }
    }
    pack24(tx + R3_FIELD_MODULE_AVAILABLE, Modules_Available());
    pack24(tx + R3_FIELD_MODULE_ENABLED, Modules_Enabled());
    tx[R3_FIELD_MODULE_REVISION] = Map_Revision();
    tx[R3_FIELD_MODULE_REVISION + 1] = Map_Revision() >> 8;
    return result;
}

/* PC 测试桥与设备共用的指令入口；不从 USB 回调执行 Flash 或屏幕操作。 */
ReplyKind Commands_Run(const uint8_t *rx, uint8_t *tx, uint32_t now) {
    uint8_t *error = tx + R3_FIELD_STATUS;
    const uint8_t *input = rx + 6;
    switch (rx[R3_FIELD_COMMAND]) {
    case R3_CMD_PANEL:
        Studio_Report(tx);
        tx[26] = Keys_StudioVersion(rx);
        return REPLY_CUSTOM;
    case R3_CMD_MODULES:
        *error = modules(input, tx);
        return REPLY_CUSTOM;
    case R3_CMD_MAP:
        *error = Map_Command(input, tx + 7);
        return REPLY_CUSTOM;
    case R3_CMD_PET:
        *error = !Studio_Pet(input, tx + 7, now);
        return REPLY_CUSTOM;
    case R3_CMD_PERFORMANCE:
        *error = !Perf_Read(input[0], input[1], tx);
        return REPLY_CUSTOM;
    case R3_CMD_MODE: {
        if (memcmp(input + 1, R3_TAG_MODE, 7) || input[0] > 3) {
            *error = 1;
            return REPLY_STATUS;
        }
        IrqState mask = Irq_Save();
        if (!Perf_Command(input[0]))
            *error = 2;
        Irq_Restore(mask);
        return REPLY_STATUS;
    }
    case R3_CMD_EFFECT:
        *error = memcmp(input + 1, R3_TAG_EFFECT, 5) || !Studio_Fx(input[0], now);
        return REPLY_STATUS;
    case R3_CMD_COMPUTER:
        *error = memcmp(input + 5, R3_TAG_COMPUTER, 5) || !Studio_PC(input, now);
        return REPLY_STATUS;
    case R3_CMD_SET:
        *error = memcmp(input + 2, R3_TAG_SET, 6) || !Studio_Set(input[0], input[1]);
        return REPLY_STATUS;
    case R3_CMD_METRICS:
        *error = memcmp(input + 13, R3_TAG_METRICS, 6) || !Studio_Metrics(input, now);
        if (!*error)
            Studio_Echo(tx + 7);
        return REPLY_CUSTOM;
    case R3_CMD_SNAPSHOT:
        *error = !Studio_Chunk(input[0], input[1], tx);
        return REPLY_CUSTOM;
    case R3_CMD_WAVES:
        *error = !Studio_Waves(input[0], input[1], tx);
        return REPLY_CUSTOM;
    default:
        return REPLY_BOARD;
    }
}

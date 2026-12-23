/* 仅 PC 渲染目标启用。DLL 每次从快照恢复独立状态，不与实机共享地址。 */
#ifdef R3_DESKTOP_RENDERER
#include "panel/inspector.h"
#include "panel/preview.h"
static Timeline local;

void Panel_PushLocalSample(const uint8_t *p, int reset) {
    if (reset)
        memset(&local, 0, sizeof local);
    chart = local;
    append_sample(p);
    local = chart;
}

static bool operand(char *out, const uint8_t *source) {
    for (int i = 0; i < 19; i++) {
        char c = source[i];
        if (c && c != '-' && c != '.' && (c < '0' || c > '9'))
            return false;
        out[i] = c;
        if (!c)
            return true;
    }
    return false;
}

int Panel_RenderSnapshot(const uint8_t *b, int len, uint32_t *pixels) {
    if (!pixels || len < 0 || (!b && len))
        return 0;
    Pad_Init();
    touch.cal = 3;
    touch.paint = 1;
    panel.page = PC;
    if (!len)
        chart = local;
    else {
        if (len < 16 || b[0] > CREST || b[1] > 7 || b[5] > 3 || b[8] < 1 || b[8] > 6 || b[9] > 16)
            return 0;
        panel.page = b[0];
        panel.fx = b[1];
        panel.on = b[2];
        panel.showcase = b[3];
        panel.saved = b[4];
        touch.cal = b[5];
        panel.limit = b[6];
        panel.rate = b[7];
        touch.paint = b[8];
        panel.origin = b[9];
        touch.retry = b[14];
        panel.brightness = panel.limit < 7 ? 0 : panel.limit < 21 ? 1 : 2;
        panel.speed = panel.rate < 75 ? 0 : panel.rate < 150 ? 1 : 2;
        const uint8_t *q = b + 16;
        len -= 16;
        if ((panel.page == HOME || panel.page == FX) && len >= 2 && q[0] == 0xa4) {
            unsigned effects = len >= 3 && q[2] ? q[2] : 255u;
            if (!(effects & (1u << panel.fx)))
                return 0;
            Modules_Restore(~(effects | ((q[1] & 15u) << 8)) & 4095u);
        }
        if (panel.page == PC) {
            if (len < (int)sizeof chart)
                return 0;
            memcpy(&chart, q, sizeof chart);
            if (chart.count > HIST)
                return 0;
            for (int j = 0; j < chart.count; j++)
                if (chart.row[j].cpu > 100 || chart.row[j].ram > 100 || chart.row[j].gpu > 100)
                    return 0;
        }
        if (panel.page == CALCULATOR) {
            if (len < 61 || !operand(calc.first, q) || !operand(calc.second, q + 19) ||
                !operand(calc.value, q + 38))
                return 0;
            calc.op = q[57];
            calc.applied = q[58];
            calc.result = q[59];
            calc.error = q[60];
        }
        if (panel.page == PET) {
            if (len < 12 || q[0] > 3 || !pal_valid(pal_unpack(q + 1)) || q[5] >= PET_PHASES || q[6] > 9 ||
                q[7] > 11 || q[10] > 1 || q[11] > 1)
                return 0;
            pet.which = q[0];
            pet.pal = pal_unpack(q + 1);
            pet.phase = q[5];
            pet.subframe = len > 12 ? q[12] : 0;
            if (pet.subframe >= PET_SUBFRAMES)
                return 0;
            pet.action = q[6];
            pet.left = q[7];
            pet.local = q[8] + 256u * q[9];
            pet.clock = q[10];
            pet.close = q[11];
            if (pet.local >= 1440)
                return 0;
        }
    }
    Page page = {.rgb = 1};
    uint8_t scan[3840];
    for (int y = 0; y < 320; y += 8) {
        Page_Render(scan, y, &page);
        for (int i = 0; i < 1920; i++) {
            uint32_t v = scan[2 * i] * 256u + scan[2 * i + 1];
            *pixels++ = 0xff000000u | (((v >> 11) * 255 / 31) << 16) | ((((v >> 5) & 63) * 255 / 63) << 8) |
                        ((v & 31) * 255 / 31);
        }
    }
    return 1;
}
#endif

#include "panel/private.h"

/* 每包 23 字节状态而非像素。第 0 包冻结数据，后续分包必须来自同一代。 */
enum { SNAP_MAX = 23 * 21, SNAP_HEAD = 16 };

static uint8_t snap[SNAP_MAX], generation, parts;

static unsigned capture_state(void) {
    memset(snap, 0, sizeof snap);
    snap[0] = panel.page;
    snap[1] = panel.fx;
    snap[2] = panel.on;
    snap[3] = panel.showcase;
    snap[4] = panel.saved;
    snap[5] = touch.cal;
    snap[6] = panel.limit;
    snap[7] = panel.rate;
    snap[8] = touch.paint;
    snap[9] = panel.origin;
    memcpy(snap + 10, &panel.clock, 4);
    snap[14] = touch.retry;
    snap[15] = chartRev;
    uint8_t *q = snap + SNAP_HEAD;
    /* 首页图标和灯效指示条都随启用掩码重排，预览端必须同时还原。 */
    if (panel.page == HOME || panel.page == FX) {
        q[0] = 0xa4;
        q[1] = Modules_Enabled() >> 8;
        q[2] = (uint8_t)Modules_Enabled();
        return SNAP_HEAD + 3;
    }
    const PanelApp *active = App_Find(panel.page);
    return SNAP_HEAD + (active && active->snapshot ? active->snapshot(q) : 0);
}

bool Studio_Chunk(uint8_t index, uint8_t id, uint8_t *tx) {
    if (!index) {
        generation++;
        parts = (capture_state() + 22) / 23;
    } else if (id != generation || index >= parts)
        return false;
    tx[7] = generation;
    tx[8] = parts;
    memcpy(tx + 9, snap + 23 * index, 23);
    return true;
}

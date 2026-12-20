#include "panel/private.h"
uint8_t chartRev;
#if R3_APP_MASK & 2
#include "monitor_state.h"
Timeline chart;
_Static_assert(sizeof(Timeline) + 16 <= 23 * 21, "chart size");

static uint32_t kbps(const Sample *r, int upload) {
    uint16_t v = upload ? (r->tx_lo | (r->tx_hi << 8)) : (r->rx_lo | (r->rx_hi << 8));
    return v == 0xffffu ? UINT32_MAX : ((uint32_t)(v & 4095u) << (v >> 12));
}

void append_sample(const uint8_t *p) {
    /* p={CPU,GPU,RAM,h,m,s,year-2000,month,day,rx16,tx16}. */
    if (chart.count == HIST)
        memmove(chart.row, chart.row + 1, sizeof(Sample) * (HIST - 1));
    else
        chart.count++;
    chart.row[chart.count - 1] = (Sample){p[0], p[1], p[2], p[9], p[10], p[11], p[12]};
    chart.year = p[6];
    chart.month = p[7];
    chart.day = p[8];
    chart.hour = p[3];
    chart.minute = p[4];
    chart.second = p[5];
    chartRev++;
}

static void clear_chart(void) {
    memset(&chart, 0, sizeof chart);
    chartRev++;
}

static uint32_t measurement(int k, int j) {
    const Sample *r = &chart.row[j];
    return k == 0 ? r->cpu : k == 1 ? r->ram : k == 2 ? r->gpu : kbps(r, k == 4);
}

static void rate_text(char out[9], uint32_t n) {
    if (n == UINT32_MAX) {
        strcpy(out, "--");
        return;
    }
    char *p = out;
    uint32_t scale = n >= 1000000u ? 1000000u : n >= 1000u ? 1000u : 1u;
    unsigned k = n / scale;
    if (k >= 100)
        *p++ = '0' + k / 100;
    if (k >= 10)
        *p++ = '0' + k / 10 % 10;
    *p++ = '0' + k % 10;
    if (scale > 1 && k < 100) {
        *p++ = '.';
        *p++ = '0' + n % scale * 10 / scale;
    }
    *p++ = scale == 1 ? 'K' : scale == 1000 ? 'M' : 'G';
    *p = 0;
}

static void graph(int k, int x, int y, uint32_t ceiling, uint16_t ink, uint16_t wash) {
    int px = -1, py = 0;
    for (int j = 0; j < chart.count; j++) {
        uint32_t n = measurement(k, j);
        if (n == UINT32_MAX) {
            px = -1;
            continue;
        }
        int xx = x + (HIST - chart.count + j) * 91 / (HIST - 1),
            yy = y + 43 - (int)(((uint64_t)n * 41) / ceiling);
        if (px < 0) {
            px = xx;
            py = yy;
        }
        for (int u = px; u <= xx; u++) {
            int a0 = py + (yy - py) * (u - px) / (xx == px ? 1 : xx - px),
                a1 = u == xx ? yy : py + (yy - py) * (u + 1 - px) / (xx - px);
            if (wash && ((u - x) % 15) != 0)
                rect(u, a0, 1, y + 45 - a0, wash);
            rect(u, a0 < a1 ? a0 : a1, 1, 2 + norm(a0 - a1), ink);
        }
        px = xx;
        py = yy;
    }
}

static void monitor(void) {
    header(L_PC);
    box(7, 43, 224, 34, BLUE);
    char stamp[] = "----/--/-- --:--:--";
    if (chart.count) {
        if (chart.month) {
            two(stamp, 20);
            two(stamp + 2, chart.year);
            two(stamp + 5, chart.month);
            two(stamp + 8, chart.day);
            two(stamp + 17, chart.second);
        }
        two(stamp + 11, chart.hour);
        two(stamp + 14, chart.minute);
    }
    /* Tight 11-pixel advance leaves breathing space inside the date band. */
    for (int i = 0; i < 19; i++) {
        char ch[2] = {stamp[i], 0};
        mono_text(16 + 11 * i, 53, ch, 2, WHITE);
    }
    static const uint16_t ink[] = {0x21df, 0x781c, 0x04b3, 0x1534, 0xfac5},
                          wash[] = {0xe71f, 0xf73f, 0xcfbc};
    const char *names[] = {"CPU", "RAM", "GPU", "Wi-Fi"};
    for (int k = 0; k < 4; k++) {
        int x = 7 + (k % 2) * 115, y = 86 + (k / 2) * 115;
        if (top >= y + 112 || top + 8 <= y)
            continue;
        box(x, y, 109, 108, WHITE);
        rect(x + 8, y + 9, 4, 14, ink[k]);
        mono_text(x + 17, y + 9, names[k], 2, NAVY);
        if (k < 3) {
            int n = chart.count ? (int)measurement(k, chart.count - 1) : 255;
            if (n == 255)
                mono_text(x + 9, y + 32, "--", 2, ink[k]);
            else {
                int digits = n == 100 ? 3 : n >= 10 ? 2 : 1;
                number(n, x + 15, y + 39, digits, ink[k]);
                label(L_PERCENT, x + 16 + digits * 15, y + 39, ink[k]);
            }
        } else
            for (int t = 0; t < 2; t++) {
                char val[9];
                rate_text(val, chart.count ? measurement(3 + t, chart.count - 1) : UINT32_MAX);
                int yy = y + 29 + t * 12;
                mono_text(x + 9, yy, t ? "TX" : "RX", 1, ink[3 + t]);
                mono_text(x + 26, yy, val, 1, NAVY);
                mono_text(x + 26 + 6 * strlen(val), yy, "bps", 1, NAVY);
            }
        if (top + 8 < y + 54 || top >= y + 102)
            continue;
        int gx = x + 9, gy = y + 55; /* White matches the tile margin: a 3-colour trace plus background fits
                                        the LCD delta cache. */
        rect(gx - 1, gy - 1, 94, 47, WHITE);
        for (int i = 0; i <= 6; i++)
            rect(gx + 15 * i, gy, 1, 45, 0xdedc);
        for (int i = 0; i <= 3; i++)
            rect(gx, gy + 14 * i, 92, 1, 0xdedc);
        if (k < 3)
            graph(k, gx, gy, 100, ink[k], wash[k]);
        else {
            uint32_t peak = 1;
            for (int i = 0; i < chart.count; i++)
                for (int t = 3; t <= 4; t++) {
                    uint32_t v = measurement(t, i);
                    if (v != UINT32_MAX && v > peak)
                        peak = v;
                }
            graph(3, gx, gy, peak, ink[3], 0xd77e);
            graph(4, gx, gy, peak, ink[4], 0);
        }
    }
}

bool Studio_PC(const uint8_t *v, uint32_t now) {
    if (!Modules_Allowed(PC) || v[0] > 100 || v[1] > 100 || v[2] > 100 || v[3] > 23 || v[4] > 59)
        return false;
    const uint8_t legacy[13] = {v[0], v[1], v[2], v[3], v[4], 0, 0, 0, 0, 255, 255, 255, 255};
    append_sample(legacy);
    panel.last_pc = now;
    panel.has_pc = true;
    if (panel.page == PC)
        dirty(40, 319);
    memcpy(panel.pc, v, 5);
    return true;
}

bool Studio_Metrics(const uint8_t *v, uint32_t now) {
    static const uint8_t days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (!Modules_Allowed(PC) || v[0] > 100 || v[1] > 100 || v[2] > 100 || v[3] > 23 || v[4] > 59 ||
        v[5] > 59 || v[6] > 99 || v[7] < 1 || v[7] > 12 || v[8] < 1 ||
        v[8] > days[v[7]] + (v[7] == 2 && !(v[6] % 4)))
        return false;
    if (!panel.has_pc || now - panel.last_pc > 2500u)
        clear_chart();
    append_sample(v);
    panel.last_pc = now;
    panel.has_pc = true;
    memcpy(panel.pc, v, 5);
    if (panel.page == PC)
        dirty(40, 319);
    return true;
}

void Studio_Echo(uint8_t *out) {
    if (!chart.count)
        return;
    const Sample *last = &chart.row[chart.count - 1];
    memcpy(out, panel.pc, 5);
    out[5] = chart.second;
    out[6] = chart.year;
    out[7] = chart.month;
    out[8] = chart.day;
    out[9] = last->rx_lo;
    out[10] = last->rx_hi;
    out[11] = last->tx_lo;
    out[12] = last->tx_hi;
}

static void update(uint32_t now) {
    if (panel.has_pc && now - panel.last_pc >= 6000u) {
        panel.has_pc = false;
        memset(panel.pc, 0xff, sizeof panel.pc);
        clear_chart();
        if (panel.page == PC)
            dirty(40, 319);
    }
}

static unsigned capture(uint8_t *q) {
    memcpy(q, &chart, sizeof chart);
    return sizeof chart;
}

const PanelApp monitorApp = {
    .id = PC, .title = L_PC, .render = monitor, .tick = update, .init = clear_chart, .snapshot = capture};
#else
bool Studio_PC(const uint8_t *v, uint32_t now) {
    (void)v;
    (void)now;
    return false;
}

bool Studio_Metrics(const uint8_t *v, uint32_t now) {
    (void)v;
    (void)now;
    return false;
}

void Studio_Echo(uint8_t *out) {
    (void)out;
}
#endif

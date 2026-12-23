#include "panel/private.h"
#include "cal_store.h"
TouchState touch;
PanelState panel;
const Key keys[R3_KEY_COUNT] = R3_KEY_RECTS;
const Point target[] = {{26, 28}, {213, 28}, {26, 291}};
static void start_ui(void);

void dirty(int lo, int hi) {
    for (int k = lo / 8; k <= hi / 8; ++k)
        touch.dirty |= 1ull << k;
}

void Pad_Refresh(void) {
    dirty(0, 319);
}

bool Pad_HasDirtyRows(void) {
    return touch.dirty != 0;
}

int Pad_NextRow(void) {
    if (!touch.dirty)
        return -1;
    int k = __builtin_ctzll(touch.dirty);
    touch.dirty &= touch.dirty - 1;
    return k * 8;
}

void Pad_Recalibrate(void) {
    touch.cal = 0;
    touch.retry = false;
    touch.held = false;
    touch.stable = 0;
    touch.release = true;
    touch.up = 0;
    Pad_Refresh();
}

void Pad_Init(void) {
    memset(&touch, 0, sizeof touch);
    touch.paint = 1;
    Pad_Recalibrate();
    start_ui();
}

int norm(int n) {
    return n < 0 ? -n : n;
}

static int det(Point b, Point c) {
    return b.x * c.y - b.y * c.x;
}

static Point sub(Point b, Point c) {
    return (Point){b.x - c.x, b.y - c.y};
}

static bool project(Point p, Point *q) {
    Point x = sub(touch.raw[1], touch.raw[0]), y = sub(touch.raw[2], touch.raw[0]),
          s = sub(p, touch.raw[0]);
    int d = det(x, y);
    if (norm(d) < 900000)
        return false;
    q->x = 26 + (int)((int64_t)187 * det(s, y) / d);
    q->y = 28 + (int)((int64_t)263 * det(x, s) / d);
    return true;
}

int hit(Point p) {
    if (p.x < 6 || p.x >= 234 || p.y < 82 || p.y >= 267)
        return -1;
    int c = (p.x - 6) / 57, r = (p.y - 82) / 37;
    for (int i = 0; i < 17; ++i) {
        Key k = keys[i];
        if (c >= k.x && c < k.x + k.w && r >= k.y && r < k.y + k.h)
            return i;
    }
    return -1;
}

void open_page(int n) {
    panel.page = n;
    touch.release = true;
    touch.up = 0;
    Pad_Refresh();
}

static void save_cal(void) {
    uint16_t v[6];
    for (int i = 0; i < 3; ++i) {
        v[i * 2] = touch.raw[i].x;
        v[2 * i + 1] = touch.raw[i].y;
    }
    panel.saved = Cal_Append(v);
    open_page(HOME);
}

static void start_ui(void) {

    memset(&panel, 0, sizeof panel);
    panel.on = true;
    panel.fx = __builtin_ctz(R3_EFFECT_MASK);
    touch.changed = true;
    panel.speed = 1;
    panel.brightness = 2;
    panel.origin = 8;
    panel.limit = SLIDER_MAX;
    panel.rate = 100;
    Light_Init();
    Apps_Init();
    memset(panel.pc, 0xff, sizeof panel.pc);
    uint16_t v[6];
    if (Cal_Load(v)) {
        for (int i = 0; i < 3; ++i)
            touch.raw[i] = (Point){v[2 * i], v[2 * i + 1]};
        touch.cal = 3;
        panel.saved = true;
        open_page(HOME);
    }
}

static void action(Point p, bool first, uint32_t now) {
    if (first)
        ++touch.taps;
    if (touch.cal < 3) {
        if (!first)
            return;
        if (touch.cal == 1) {
            Point t = sub(p, touch.raw[0]);
            if (norm(t.x) + norm(t.y) < 1300) {
                touch.retry = true;
                Pad_Refresh();
                return;
            }
        }
        touch.raw[touch.cal++] = p;
        touch.retry = false;
        if (touch.cal == 3 && !project(p, &touch.pix)) {
            touch.cal = 0;
            touch.retry = true;
        } else if (touch.cal == 3)
            save_cal();
        touch.release = true;
        touch.up = 0;
        Pad_Refresh();
        return;
    }
    if (!project(p, &touch.pix))
        return;
    p = touch.pix;
    if (p.x < 0 || p.x >= 240 || p.y < 0 || p.y >= 320)
        return;
    handle_ui(p, first, now);
}

void Pad_Sample(bool pressed, bool valid, uint16_t u, uint16_t v, uint32_t now) {
    if (!pressed) {
        if (touch.up < 3)
            ++touch.up;
        if (touch.up >= 3) {
            touch.held = false;
            touch.release = false;
            touch.stable = 0;
        }
        return;
    }
    touch.up = 0;
    if (touch.release)
        return;
    if (!valid)
        return;
    touch.u = u;
    touch.v = v;
    ++touch.samples;
    if (u < 40 || u > 4055 || v < 40 || v > 4055) {
        touch.stable = 0;
        return;
    }
    ++touch.valid;
    if (touch.held)
        return;
    Point p = {u, v};
    Point delta = sub(p, touch.last);
    touch.last = p;
    if (!touch.stable || norm(delta.x) > 130 || norm(delta.y) > 130) {
        touch.stable = 1;
        return;
    }
    if (touch.stable < 3)
        ++touch.stable;
    if (touch.stable < 3 && !touch.held)
        return;
    action(p, !touch.held, now);
    touch.held = true;
}

void Pad_Tick(uint32_t now) {
    Apps_Tick(now);
    Light_Tick(now);
}

bool Pad_IsCalculator(void) {
    return touch.cal == 3 && panel.page == CALCULATOR;
}

#ifdef R3_CAST_LAB
bool Pad_CanCast(void) {
    // 计算器会吞掉本地数字键，投屏前必须先退出。
    return touch.cal == 3 && panel.page != CALCULATOR;
}

void Pad_EndCast(void) {
    // 直到松开才重新接收点击，避免退出手势触发底下的喂食或校准按钮。
    open_page(panel.page);
}
#endif

void Pad_RestoreLight(void) {
    touch.changed = true;
}

void Pad_Keys(uint32_t presses) {
    const PanelApp *active = App_Find(panel.page);
    if (touch.cal == 3 && active && active->keys)
        active->keys(presses);
    if (!presses || !panel.on || panel.fx != RIPPLE)
        return;
    for (int i = 0; i < 17; i++)
        if (presses & (1u << i))
            wave_start(i);
    if (panel.page == FX)
        dirty(97, 262);
}

static void put(uint8_t *p, unsigned v) {
    p[0] = v;
    p[1] = v >> 8;
}

void Pad_Report(uint8_t *t) {
    t[7] = touch.cal;
    t[8] = touch.paint;
    t[9] = touch.held;
    t[10] = 0;
    t[11] = touch.retry;
    put(t + 12, touch.u);
    put(t + 14, touch.v);
    put(t + 16, touch.pix.x);
    put(t + 18, touch.pix.y);
    put(t + 20, touch.samples);
    put(t + 22, touch.valid);
    put(t + 24, touch.taps);
    memset(t + 26, 0, 3);
    t[30] = 0x54;
    t[31] = 1;
}

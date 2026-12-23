#define R3_FONT_DATA
#include "panel/private.h"
static const uint16_t tint[] = {0xffff, 0xf9c7, 0xff05, 0x3e2c, 0x1e9d, 0x229f, 0x925f};
/* 240x320 RGB565; clip primitives to the pending eight scanlines. */
uint8_t *buf;
int top;

void rect(int x, int y, int w, int h, uint16_t c) {
    int end = y + h < top + 8 ? y + h : top + 8;
    if (y < top)
        y = top;
    if (y >= end || x >= 240 || x + w <= 0)
        return;
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (x + w > 240)
        w = 240 - x;
    // 一次复制两个同色 RGB565 像素，保持屏幕线序，奇数宽度补最后一个像素。
    const uint8_t pair[4] = {c >> 8, (uint8_t)c, c >> 8, (uint8_t)c};
    for (; y < end; ++y) {
        uint8_t *p = buf + 2 * ((y - top) * 240 + x);
        int i = 0;
        for (; i + 1 < w; i += 2)
            memcpy(p + 2 * i, pair, sizeof pair);
        if (i < w)
            memcpy(p + 2 * i, pair, 2);
    }
}

void label(unsigned id, int cx, int cy, uint16_t c) {
    Glyph g = font[id];
    int x = cx - g.w / 2, y = cy - g.h / 2;
    if (y >= top + 8 || y + g.h <= top)
        return;
    // 每个字只裁剪一次，字模里的亮点不再逐点调用 rect。
    int left = x < 0 ? -x : 0, right = x + g.w > 240 ? 240 - x : g.w;
    if (right <= left)
        return;
    for (int j = y < top ? top - y : 0; j < g.h && y + j < top + 8; ++j) {
        uint8_t *p = buf + 2 * ((y + j - top) * 240 + x + left);
        for (int i = left; i < right; ++i, p += 2) {
            int b = j * g.w + i;
            if (g.p[b / 8] & (128 >> (b % 8))) {
                p[0] = c >> 8;
                p[1] = c;
            }
        }
    }
}

void box(int x, int y, int w, int h, uint16_t c) {
    rect(x + 2, y + 3, w, h, NAVY);
    rect(x, y, w, h, NAVY);
    rect(x + 2, y + 2, w - 4, h - 4, c);
}

static void tick(int x, int y, uint16_t c) {
    for (int i = 0; i < 6; ++i)
        rect(x - 8 + i, y - 1 + i, 3, 3, c);
    for (int i = 0; i < 11; ++i)
        rect(x - 3 + i, y + 4 - i, 3, 3, c);
}

void number(int v, int x, int y, int digits, uint16_t c) {
    if (v == 255 && panel.page == PC) {
        for (int j = 0; j < digits; j++)
            rect(x + 15 * j - 4, y - 1, 9, 3, c);
        return;
    }
    for (int i = digits - 1; i >= 0; i--) {
        label(L_0 + v % 10, x + 15 * i, y, c);
        v /= 10;
    }
}

void button(int x, int y, int w, int h, int id, int color) {
    box(x, y, w, h, color);
    label(id, x + w / 2, y + h / 2, color == BLUE ? WHITE : NAVY);
}

void header(int title) {
    rect(0, 0, 240, 36, NAVY);
    if (panel.page != HOME) {
        rect(6, 4, 56, 28, GOLD);
        label(L_BACK, 34, 18, NAVY);
        label(title, 150, 18, WHITE);
    } else {
        rect(12, 9, 5, 18, GOLD);
        label(L_TITLE2, 82, 18, WHITE);
        rect(184, 6, 43, 24, GOLD);
        label(L_R3, 205, 18, NAVY);
    }
}

static void home(void) {
    header(L_HOME);
    box(9, 46, 220, 67, BLUE);
    label(L_FX, 66, 77, WHITE);
    for (int i = 0; i < 8; i++) {
        int h = 12 + ((i * 19 + 7) % 31);
        rect(126 + i * 12, 98 - h, 8, h, tint[1 + i % 6]);
    }
    for (int slot = 0; slot < 4; slot++) {
        const PanelApp *entry = App_Slot(slot);
        if (!entry)
            break;
        int i = entry->id - 2;
        int x = 9 + (slot % 2) * 113, y = 123 + (slot / 2) * 72;
        box(x, y, 106, 62, i == 0 ? GOLD : WHITE);
        label(entry->title, x + 53, y + 40, NAVY);
        if (i == 0) {
            rect(x + 41, y + 6, 24, 20, NAVY);
            rect(x + 44, y + 9, 18, 4, GOLD);
            for (int k = 0; k < 3; k++)
                for (int r = 0; r < 2; r++)
                    rect(x + 44 + 7 * k, y + 15 + 5 * r, 4, 3, GOLD);
        }
        if (i == 1)
            for (int k = 0; k < 9; k++) {
                int h = 4 + (k * 7) % 13;
                rect(x + 25 + 7 * k, y + 24 - h, 5, h, BLUE);
            }
        if (i == 2) {
            rect(x + 42, y + 7, 5, 9, NAVY);
            rect(x + 59, y + 7, 5, 9, NAVY);
            rect(x + 42, y + 12, 22, 13, NAVY);
            rect(x + 45, y + 15, 16, 7, GOLD);
            rect(x + 48, y + 16, 2, 4, NAVY);
            rect(x + 56, y + 16, 2, 4, NAVY);
        }
        if (i == 3) {
            rect(x + 45, y + 7, 17, 17, NAVY);
            rect(x + 48, y + 10, 11, 11, GOLD);
            rect(x + 51, y + 13, 5, 5, BLUE);
        }
    }
    label(panel.saved ? L_READY : L_VOL, 56, 291, NAVY);
    button(107, 270, 122, 39, L_SET, WHITE);
}

static void effects_page(void) {
    header(L_FX);
    button(8, 45, 45, 44, L_ARL, WHITE);
    button(184, 45, 45, 44, L_ARR, WHITE);
    label(L_A0 + panel.fx, 119, 65, NAVY);
    int pos = 120 - __builtin_popcount(Modules_Enabled() & 255) * 15 / 2;
    for (int i = 0; i < 8; i++)
        if (Effect_Allowed(i)) {
            rect(pos, 83, 11, 4, i == panel.fx ? BLUE : 0xce59);
            pos += 15;
        }
    if (panel.fx == RIPPLE) {
        for (int i = 0; i < 17; i++) {
            Key k = keys[i];
            int x = 8 + 57 * k.x, y = 99 + 32 * k.y;
            button(x, y, 57 * k.w - 7, 32 * k.h - 6, k.label, i == panel.origin ? GOLD : WHITE);
        }
    } else {
        for (int i = 0; i < 8; i++)
            rect(9 + i * 28, 101, 25, 10, tint[(i + panel.fx) % 6 + 1]);
        for (int r = 0; r < 2; r++) {
            int y = 124 + 51 * r;
            label(r ? L_LUM : L_SPEED, 27, y + 18, NAVY);
            for (int j = 0; j < 3; j++)
                button(53 + 60 * j, y, 55, 36, (r ? L_DIM : L_SLOW) + j,
                       (r ? panel.brightness : panel.speed) == j ? GOLD : WHITE);
        }
        for (int j = 0; j < 6; j++) {
            box(8 + 38 * j, 222, 32, 32, tint[j + 1]);
            if (touch.paint == j + 1)
                tick(23 + 38 * j, 237, j >= 4 ? WHITE : NAVY);
        }
    }
    button(8, 270, 68, 39, panel.on ? L_STOP : L_ON, WHITE);
    button(85, 270, 68, 39, L_COLOR, tint[touch.paint]);
    if (touch.paint >= 5)
        label(L_COLOR, 119, 289, WHITE);
    button(162, 270, 68, 39, L_DEMO, panel.showcase ? GOLD : BLUE);
}

static const char glyph_set[] = "0123456789-:./% KMGbpsWiFURACPTX";
static const uint8_t mono[][7] = {{14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14},
                                  {14, 17, 1, 2, 4, 8, 31},     {30, 1, 1, 14, 1, 1, 30},
                                  {2, 6, 10, 18, 31, 2, 2},     {31, 16, 30, 1, 1, 17, 14},
                                  {6, 8, 16, 30, 17, 17, 14},   {31, 1, 2, 4, 8, 8, 8},
                                  {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 2, 12},
                                  {0, 0, 0, 31, 0, 0, 0},       {0, 4, 4, 0, 4, 4, 0},
                                  {0, 0, 0, 0, 0, 6, 6},        {1, 1, 2, 4, 8, 16, 16},
                                  {25, 26, 2, 4, 8, 11, 19},    {0},
                                  {17, 18, 20, 24, 20, 18, 17}, {17, 27, 21, 21, 17, 17, 17},
                                  {14, 17, 16, 23, 17, 17, 14}, {16, 16, 30, 17, 17, 17, 30},
                                  {0, 30, 17, 17, 30, 16, 16},  {0, 0, 15, 16, 14, 1, 30},
                                  {17, 17, 17, 21, 21, 27, 17}, {4, 0, 12, 4, 4, 4, 14},
                                  {31, 16, 16, 30, 16, 16, 16}, {17, 17, 17, 17, 17, 17, 14},
                                  {30, 17, 17, 30, 20, 18, 17}, {14, 17, 17, 31, 17, 17, 17},
                                  {14, 17, 16, 16, 16, 17, 14}, {30, 17, 17, 30, 16, 16, 16},
                                  {31, 4, 4, 4, 4, 4, 4},       {17, 17, 10, 4, 10, 17, 17}};
_Static_assert(sizeof(mono) / sizeof(mono[0]) == sizeof(glyph_set) - 1, "glyphs");

void mono_text(int x, int y, const char *str, int z, uint16_t ink) {
    if (y >= top + 8 || y + 7 * z <= top)
        return;
    for (; *str; str++, x += 6 * z) {
        const char *p = strchr(glyph_set, *str);
        if (!p)
            continue;
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < 5; i++)
                if (mono[p - glyph_set][j] & (16 >> i))
                    rect(x + i * z, y + j * z, z, z, ink);
    }
}

void two(char *t, unsigned n) {
    t[0] = '0' + n / 10 % 10;
    t[1] = '0' + n % 10;
}

void Page_Render(uint8_t *pixels, unsigned y, const Page *page) {
    buf = pixels;
    top = y;
    if (page->bars) {
        for (int i = 0; i < 8; ++i)
            rect(30 * i, 0, 30, 320, i < 6 ? tint[i + 1] : (i == 6 ? WHITE : NAVY));
        return;
    }
    rect(0, 0, 240, 320, PAPER);
    if (touch.cal < 3) {
        for (int j = 6; j < 320; j += 12)
            for (int i = 6; i < 240; i += 12)
                rect(i, j, 1, 1, 0xded9);
        box(18, 93, 202, 132, WHITE);
        rect(20, 95, 198, 34, BLUE);
        label(L_CAL_TITLE, 81, 112, WHITE);
        rect(163, 100, 45, 24, GOLD);
        label(L_P1 + touch.cal, 185, 112, NAVY);
        label(touch.retry ? L_RETRY : L_TARGET, 119, 155, NAVY);
        label(L_RELEASE, 119, 184, BLUE);
        for (int i = 0; i < 3; ++i)
            rect(83 + i * 26, 204, 20, 5, i <= touch.cal ? BLUE : 0xdeff);
        Point q = target[touch.cal];
        rect(q.x - 13, q.y - 13, 27, 27, NAVY);
        rect(q.x - 11, q.y - 11, 23, 23, GOLD);
        rect(q.x - 19, q.y - 1, 39, 3, NAVY);
        rect(q.x - 1, q.y - 19, 3, 39, NAVY);
        rect(q.x - 2, q.y - 2, 5, 5, 0xf9c7);
        return;
    }
    if (panel.page == HOME)
        home();
    else if (panel.page == FX)
        effects_page();
    else {
        const PanelApp *active = App_Find(panel.page);
        if (active)
            active->render();
    }
}

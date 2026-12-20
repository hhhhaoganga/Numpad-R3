#pragma once
/* 面板仅由主循环调用。中断和 USB 适配器只允许使用公开头文件。 */
#include "panel.h"
#include "pad_font.h"
#include <string.h>
#ifndef R3_EFFECT_MASK
#define R3_EFFECT_MASK 255
#endif
#ifndef R3_APP_MASK
#define R3_APP_MASK 15
#endif
_Static_assert(R3_EFFECT_MASK > 0 && R3_EFFECT_MASK <= 255 && R3_APP_MASK >= 0 && R3_APP_MASK <= 15,
               "Invalid module selection");

typedef struct {
    int x, y;
} Point;

typedef struct {
    uint8_t x, y, w, h, label;
} Key;

typedef struct {
    Point raw[3], last, pix;
    uint64_t dirty;
    uint32_t taps, valid, samples;
    uint16_t u, v;
    uint8_t cal, paint, stable, up;
    bool held, release, changed, retry;
} TouchState;

extern TouchState touch;

enum { HOME, FX, CALCULATOR, PC, PET, CREST };

enum { WAVE, WHEEL, BREATH, STARS, SCAN, RIPPLE, RAIN, STATIC_COLOR, EFFECTS };

typedef struct {
    int page, fx, speed, brightness, origin;
    uint8_t limit, rate;
    bool on, showcase, saved;
    uint32_t last, clock, frac, ring, advance, frames;
    uint8_t pc[5];
    uint32_t last_pc;
    bool has_pc;
} PanelState;

extern PanelState panel;

enum { NAVY = 0x10e7, BLUE = 0x1a94, PAPER = 0xffbb, GOLD = 0xff05, WHITE = 0xffff };

extern uint8_t *buf;
extern int top;
extern const Key keys[R3_KEY_COUNT];
void rect(int x, int y, int w, int h, uint16_t c);
void box(int x, int y, int w, int h, uint16_t c);
void label(unsigned id, int x, int y, uint16_t c);
void header(int title);
void button(int x, int y, int w, int h, int id, int color);
void number(int v, int x, int y, int digits, uint16_t c);
void mono_text(int x, int y, const char *str, int z, uint16_t ink);
void two(char *t, unsigned n);
void dirty(int lo, int hi);
void open_page(int n);
int norm(int n);
int hit(Point p);
bool handle_ui(Point p, bool first, uint32_t now);

/* 描述符按协议 ID 寻址，菜单位置是临时的。snapshot 返回额外字节数。 */
typedef struct {
    int id, title;
    void (*render)(void);
    void (*init)(void);
    void (*tick)(uint32_t now);
    void (*tap)(Point p);
    void (*keys)(uint32_t presses);
    unsigned (*snapshot)(uint8_t *out);
} PanelApp;

extern const PanelApp calculatorApp, monitorApp, petApp, badgeApp;
const PanelApp *App_Find(unsigned id);
const PanelApp *App_Slot(unsigned position);
void Apps_Init(void);
void Apps_Tick(uint32_t now);
bool Effect_Allowed(unsigned id);
int Effect_Step(int from, int step);
void select_fx(int n);
RgbQ3 pixel(int i);
unsigned hash32(unsigned x);
int clamp(int x, int cap);
void Light_Tick(uint32_t now);
void Light_Init(void);
void wave_reset(void);
void wave_start(int key);
void wave_prune(void);
void wave_init(void);
extern uint8_t waveCount, waveRev, chartRev;
extern const Point target[3];

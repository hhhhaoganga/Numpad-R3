#include "panel/private.h"

/* 固件裁剪决定上限，用户只修改其子集。关闭灯光是另一项开关。 */
#define AVAILABLE (R3_EFFECT_MASK | (R3_APP_MASK << 8))
static uint32_t enabled = AVAILABLE;
static const PanelApp *const apps[4] = {
#if R3_APP_MASK & 1
    [CALCULATOR - 2] = &calculatorApp,
#endif
#if R3_APP_MASK & 2
    [PC - 2] = &monitorApp,
#endif
#if R3_APP_MASK & 4
    [PET - 2] = &petApp,
#endif
#if R3_APP_MASK & 8
    [CREST - 2] = &badgeApp,
#endif
#if !R3_APP_MASK
    NULL
#endif
};
uint32_t Modules_Available(void) {
    return AVAILABLE;
}

uint32_t Modules_Enabled(void) {
    return enabled;
}

bool Modules_Allowed(unsigned page) {
    return page < 2 || (page <= CREST && (enabled & (1u << (page + 6))));
}

bool Effect_Allowed(unsigned id) {
    return id < EFFECTS && (enabled & (1u << id));
}

int Effect_Step(int from, int step) {
    for (int n = 0; n < EFFECTS; n++) {
        from = (from + EFFECTS + step) % EFFECTS;
        if (Effect_Allowed(from))
            return from;
    }
    return __builtin_ctz(R3_EFFECT_MASK);
}

void Modules_Restore(uint32_t disabled) {
    enabled = AVAILABLE & ~disabled;
    /* 从全量版切到精简版时，原配置可能把余下的灯效全关了。 */
    if (!(enabled & 255u))
        enabled |= R3_EFFECT_MASK;
    if (!Effect_Allowed(panel.fx)) {
        bool wasOn = panel.on;
        select_fx(Effect_Step(-1, 1));
        panel.on = wasOn;
    }
    if (!Modules_Allowed(panel.page))
        open_page(HOME);
    Pad_Refresh();
}

const PanelApp *App_Find(unsigned id) {
    return id >= 2 && Modules_Allowed(id) ? apps[id - 2] : NULL;
}

const PanelApp *App_Slot(unsigned slot) {
    for (unsigned id = 2; id <= CREST; id++) {
        const PanelApp *app = App_Find(id);
        if (app && !slot--)
            return app;
    }
    return NULL;
}

void Apps_Init(void) {
    enabled = AVAILABLE;
    for (unsigned i = 0; i < 4; i++)
        if (apps[i] && apps[i]->init)
            apps[i]->init();
}

void Apps_Tick(uint32_t now) {
    for (unsigned i = 0; i < 4; i++)
        if (apps[i] && Modules_Allowed(i + 2) && apps[i]->tick)
            apps[i]->tick(now);
}

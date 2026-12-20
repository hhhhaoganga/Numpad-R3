#include "panel/private.h"

bool handle_ui(Point p, bool first, uint32_t now) {
    if (!first)
        return true;
    if (panel.page != HOME && p.y < 39 && p.x < 76) {
        open_page(HOME);
        return true;
    }
    if (panel.page == HOME) {
        if (p.y >= 44 && p.y < 119) {
            open_page(FX);
            if (!panel.on)
                select_fx(panel.fx);
        } else if (p.y >= 120 && p.y < 263) {
            const PanelApp *chosen = App_Slot((p.x >= 120) + 2 * (p.y >= 192));
            if (chosen)
                open_page(chosen->id);
        } else if (p.y >= 266 && p.x >= 103) {
            Pad_Recalibrate();
            panel.page = HOME;
        }
        return true;
    }
    const PanelApp *active = App_Find(panel.page);
    if (active && active->tap)
        active->tap(p);
    if (panel.page != FX || p.y < 40)
        return true;
    if (p.y >= 265 && p.x >= 160) {
        panel.showcase = !panel.showcase;
        if (panel.showcase) {
            select_fx(Effect_Step(-1, 1));
            panel.advance = now + 4400;
        }
        Pad_Refresh();
        return true;
    }
    panel.showcase = false;
    if (p.y < 96) {
        select_fx(Effect_Step(panel.fx, p.x < 62 ? -1 : 1));
        return true;
    }
    if (p.y >= 265 && p.x < 80) {
        panel.on = !panel.on;
        wave_reset();
        if (panel.on && panel.fx == RIPPLE)
            wave_start(panel.origin);
    } else {
        panel.on = true;
        if (p.y >= 265) {
            touch.paint = touch.paint % 6 + 1;
            if (panel.fx == RIPPLE)
                wave_start(panel.origin);
        } else if (panel.fx == RIPPLE) {
            Point q = {p.x, 82 + (p.y - 97) * 37 / 32};
            int k = hit(q);
            if (k >= 0) {
                wave_start(k);
            }
        } else if (p.y >= 218) {
            touch.paint = 1 + clamp((p.x - 6) / 38, 5);
        } else if (p.y >= 169) {
            panel.brightness = clamp((p.x - 52) / 60, 2);
            panel.limit = fx_limit(panel.brightness);
        } else if (p.y >= 117) {
            panel.speed = clamp((p.x - 52) / 60, 2);
            panel.rate = 50u << panel.speed;
        }
    }
    touch.changed = true;
    Pad_Refresh();
    return true;
}

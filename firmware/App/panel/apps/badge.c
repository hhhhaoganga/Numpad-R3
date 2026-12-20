#include "panel/private.h"
#if R3_APP_MASK & 8
#include "crest.h"

static void badge(void) {
    header(L_CREST);
    box(17, 54, 204, 199, WHITE);
    for (int j = top; j < top + 8; j++)
        if (j >= 153 - CH / 2 && j < 153 - CH / 2 + CH) {
            uint8_t *p = buf + 2 * ((j - top) * 240 + 119 - CW / 2);
            for (int x = 0; x < CW; x++) {
                uint16_t c = crest[j - 153 + CH / 2][x];
                *p++ = c >> 8;
                *p++ = c;
            }
        }
    label(L_MARK, 120, 279, NAVY);
    label(L_MARK2, 120, 303, BLUE);
}

const PanelApp badgeApp = {.id = CREST, .title = L_CREST, .render = badge};
#endif

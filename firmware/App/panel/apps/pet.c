#include "panel/private.h"
#if R3_APP_MASK & 4
#include "pet_state.h"
PetState pet;
static const uint16_t pet_levels[] = {0, 60, 180, 360, 700};

int pet_level(unsigned xp) {
    int i = 0;
    while (i < 4 && xp >= pet_levels[i + 1])
        i++;
    return i;
}

void pet_init(void) {
    memset(&pet, 0, sizeof pet);
    pet.pal = (Pal){65, 58, 0};
    pet.close = false;
}

static void pet_decay(uint32_t until) {
    if (until <= pet.utc)
        return;
    unsigned food = until / 12 - pet.utc / 12, water = until / 9 - pet.utc / 9;
    Pal *p = &pet.pal;
    p->food = p->food > food ? p->food - food : 0;
    p->water = p->water > water ? p->water - water : 0;
    pet.utc = until;
}

// 按经过的毫秒推进相位，错过的帧只补时间，不在主循环连续重绘。
void pet_tick(uint32_t now) {
    bool pending = panel.page == PET && Pad_HasDirtyRows();
    uint32_t dt = now - pet.minuteStart;
    if (dt >= 60000u) {
        uint32_t minutes = dt / 60000u;
        pet.minuteStart += minutes * 60000u;
        pet_decay(pet.utc + minutes);
        pet.local = (pet.local + minutes) % 1440;
        if (panel.page == PET)
            dirty(0, 263);
    }
    dt = now - pet.frameStart;
    // 先画完上一姿势的所有条带，避免动画一直抢占下方区域。下一次按实际时间追赶。
    if (dt < PET_STEP_MS || pending)
        return;
    uint32_t steps = dt / PET_STEP_MS;
    pet.frameStart += PET_STEP_MS * steps;
    unsigned elapsed = pet.subframe + steps;
    unsigned keys = elapsed / PET_SUBFRAMES;
    pet.subframe = elapsed % PET_SUBFRAMES;
    pet.phase = (pet.phase + keys) % PET_PHASES;
    pet.left = keys >= pet.left ? 0 : pet.left - keys;
    if (panel.page == PET)
        dirty(40, 223);
}

static void pet_add(int kind, unsigned amount) {
    Pal *p = &pet.pal;
    uint8_t *v = kind ? &p->water : &p->food;
    if (amount > 100u - *v)
        amount = 100u - *v;
    *v += amount;
    p->xp = p->xp + amount > 700 ? 700 : p->xp + amount;
}

/* 1..3 food, water or pat; 4..7 switch appearance; 8 toggles the lens. */
void pet_action(int cmd) {
    if (cmd == 8) {
        pet.close = !pet.close;
        pet.selected = true;
    } else if (cmd >= 4 && cmd <= 7) {
        pet.which = cmd - 4;
        pet.selected = true;
    } else if (cmd > 0 && cmd <= 3) {
        Pal *p = &pet.pal;
        int before = pet_level(p->xp);
        pet.action = cmd;
        pet.left = 11;
        if (cmd < 3) {
            unsigned v = cmd == 1 ? p->food : p->water, add = v < 65 ? 35 : 100 - v;
            if (!add)
                pet.action = cmd + 3;
            if (!pet.clock) {
                uint8_t *c = &pet.credit[cmd - 1];
                *c = *c + add < 100 ? *c + add : 100;
            }
            pet_add(cmd - 1, add);
            if (pet_level(p->xp) > before)
                pet.action = 9;
        }
    }
    if (panel.page == PET)
        dirty(0, 263);
}

static void pet_tap(Point p) {
    if (p.y >= 268 && p.y < 315)
        pet_action(1 + p.x / 80);
    else if (p.y >= 39 && p.y < 222) {
        if ((p.x < 46 || p.x >= 194) && p.y >= 97 && p.y < 160)
            pet_action(4 + (pet.which + (p.x < 46 ? 3 : 1)) % 4);
        else
            pet_action(8);
    }
}

static void pal_pack(uint8_t *q, Pal p) {
    q[0] = p.food;
    q[1] = p.water;
    q[2] = p.xp;
    q[3] = p.xp >> 8;
}

Pal pal_unpack(const uint8_t *q) {
    return (Pal){q[0], q[1], q[2] + 256u * q[3]};
}

bool pal_valid(Pal p) {
    return p.food <= 100 && p.water <= 100 && p.xp <= 700;
}

/* 0x4c: R3:PET, action|restore, UTC minute, wall minute, second,
 * appearance + nutrition + XP + zoom + saved UTC. No writes to MCU flash. */
bool Studio_Pet(const uint8_t *in, uint8_t *out, uint32_t now) {
    uint32_t utc, stamp;
    memcpy(&utc, in + 7, 4);
    memcpy(&stamp, in + 20, 4);
    unsigned local = in[11] + 256u * in[12], cmd = in[6] & 127;
    if (!Modules_Allowed(PET) || memcmp(in, R3_TAG_PET, 6) || !utc || utc > 200000000u || local >= 1440 ||
        in[13] >= 60 || cmd > 8)
        return false;
    bool first = !pet.clock;
    if (first && (in[6] & 128)) {
        Pal v = pal_unpack(in + 15);
        if (in[14] > 3 || !pal_valid(v) || in[19] > 1 || !stamp || stamp > 200000000u)
            return false;
        if (!pet.selected) {
            pet.which = in[14];
            pet.close = in[19];
        }
        pet.pal = v;
        pet.utc = stamp;
        pet_decay(utc);
        for (int j = 0; j < 2; j++)
            pet_add(j, pet.credit[j]);
    } else if (first)
        pet.utc = utc;
    bool change = first || local != pet.local || utc > pet.utc;
    pet_decay(utc);
    pet.local = local;
    pet.clock = true;
    pet.minuteStart = now - in[13] * 1000u;
    if (cmd)
        pet_action(cmd);
    if (change && panel.page == PET)
        dirty(0, 263);
    out[0] = pet.which;
    pal_pack(out + 1, pet.pal);
    out[5] = pet.close;
    memcpy(out + 6, &pet.utc, 4);
    return true;
}

static void pet_snapshot(uint8_t *q) {
    q[0] = pet.which;
    pal_pack(q + 1, pet.pal);
    q[5] = pet.phase;
    q[6] = pet.action;
    q[7] = pet.left;
    q[8] = pet.local;
    q[9] = pet.local >> 8;
    q[10] = pet.clock;
    q[11] = pet.close;
    q[12] = pet.subframe; // 使用第二个快照包已有的填充字节；旧版只读取前 12 字节。
}

#include "pet_art.h"

/* The framebuffer is never allocated: each call covers just eight TFT lines. */
static void pal_star(int x, int y, int r, int c) {
    rect(x - r, y, 2 * r + 1, 1, c);
    rect(x, y - r, 1, 2 * r + 1, c);
    if (r > 2)
        rect(x - 1, y - 1, 3, 3, c);
}

/* Keep the original white matte, including pale fabric, anti-aliased
 * edges and contact shadows. The clock and sleep pose signal night. */
static void pal_sky(int hour) {
    rect(9, 42, 220, 174, WHITE);
    if (hour < 7 || hour >= 23) {
        for (int j = -6; j <= 6; j++) {
            int w = 6 - j * j / 9;
            rect(36 - w, 84 + j, 2 * w + 1, 1, 0x6b9b);
            if (j < 4)
                rect(39 - w, 82 + j, 2 * w + 1, 1, WHITE);
        }
    }
}

// 用 1/64 像素定点插值，最后取样时才对齐整数像素，不模糊原图边缘。
enum { UNIT = 64 };

static int bob(unsigned t, unsigned stride, unsigned offset) {
    static const int16_t curve[16] = {-5, 32, 69, 100, 121, 128, 121, 100,
                                      69, 32, -5, -36, -57, -64, -57, -36};
    unsigned i = (t / stride + offset) % 16;
    int a = curve[i], b = curve[(i + 1) % 16];
    return a + (b - a) * (int)(t % stride) / (int)stride;
}

static void pal_sprite(bool sleep) {
    // 逐行反查同一张立绘，脚部少动，发梢和衣角叠加横向偏移。闭眼只覆盖差分像素。
    static const int8_t jump[] = {0, 1, 3, 5, 4, 2, 1, 2, 4, 3, 1, 0};
    int f = pet.phase;
    bool blink = sleep || f == 12 || f == 38 || (pet.left > 4 && pet.action == 3);
    const uint16_t *spec = pet_spec + 4 * (2 * pet.which + pet.close), *pal = pet_palette + spec[1];
    int x0 = 119 - spec[0] / 2, r0 = spec[2];
    // 48 个动作相位内，呼吸 3 周、发梢摆动 2 周、重心平移 1 周，首尾连续。
    unsigned t = f * PET_SUBFRAMES + pet.subframe;
    int rise = bob(t, PET_SUBFRAMES, 0);
    if (pet.left && pet.action != 4 && pet.action != 5) {
        int a = jump[pet.left], b = jump[pet.left - 1];
        rise += a * UNIT + (b - a) * pet.subframe * UNIT / PET_SUBFRAMES;
    }
    int shift = bob(t, 3 * PET_SUBFRAMES, 4);
    for (int y = top; y < top + 8; y++) {
        if (y < 42 || y >= 216)
            continue;
        int rel = y - 44;
        int row = rel + rise * (172 - rel) / (172 * UNIT);
        if (row < 0 || row >= 172)
            continue;
        int i = row + r0, start = pet_ranges[i * 2], len = pet_ranges[i * 2 + 1];
        int wind = bob(t, 3 * PET_SUBFRAMES / 2, row / 12);
        int side = wind * (row > 90 ? 2 : 1);
        uint8_t *p = buf + 480 * (y - top);
        const uint8_t *tex = pet_tex + pet_offset[i];
        int lid = -1;
        if (blink && row < 112) {
            int pos = spec[3] * 3;
            while (pet_lids[pos + 1] < row)
                pos += 3;
            if (pet_lids[pos + 1] == row)
                lid = pos;
        }
        /* Inverse mapping avoids white seams when the tips sway outward. */
        for (int dx = x0 + start - 10; dx < x0 + start + len + 10; dx++) {
            if (dx < 9 || dx >= 229)
                continue; /* Clip the swaying portrait to the inner frame. */
            int dist = dx > 119 ? dx - 119 : 119 - dx;
            int sway = dist > 33 ? side * (dist - 33) : 0;
            int x = dx - x0 - (shift * 40 + sway) / (40 * UNIT);
            if (x < start || x >= start + len)
                continue;
            unsigned id = tex[x - start];
            if (lid >= 0) {
                while (pet_lids[lid + 1] == row && pet_lids[lid] < x)
                    lid += 3;
                if (pet_lids[lid + 1] == row && pet_lids[lid] == x)
                    id = pet_lids[lid + 2];
            }
            if (!id)
                continue;
            uint16_t ink = pal[id];
            p[2 * dx] = ink >> 8;
            p[2 * dx + 1] = ink;
        }
    }
}

static void pal_feedback(int mood) {
    int x = 177, y = 108 + 2 * pet.left - (2 * pet.subframe) / PET_SUBFRAMES;
    if (mood == 6) {
        x = 193;
        y = 95 - (pet.phase % 16) / 2;
        for (int i = 0; i < 2; i++, x += 9, y -= 10) {
            rect(x, y, 6, 2, BLUE);
            for (int j = 0; j < 5; j++)
                rect(x + 4 - j, y + 1 + j, 2, 1, BLUE);
            rect(x, y + 6, 6, 2, BLUE);
        }
        return;
    }
    if (!pet.left || mood == 4 || mood == 5)
        return;
    if (mood == 1) {
        rect(x - 7, y - 6, 15, 12, NAVY);
        rect(x - 5, y - 8, 11, 16, NAVY);
        rect(x - 5, y - 5, 11, 10, 0xfa4a);
        rect(x - 3, y - 4, 3, 3, WHITE);
        rect(x, y - 11, 2, 6, NAVY);
        rect(x + 2, y - 11, 5, 3, 0x3da8);
    } else if (mood == 2) {
        for (int j = 0; j < 16; j++) {
            int w = j < 11 ? j / 2 + 1 : 16 - j;
            rect(x - w, y + j - 10, w * 2 + 1, 1, NAVY);
            if (w > 1)
                rect(x - w + 1, y + j - 10, w * 2 - 1, 1, 0x249f);
        }
        rect(x - 2, y - 2, 2, 4, WHITE);
    } else {
        rect(x - 6, y - 6, 5, 11, 0xf9ce);
        rect(x + 2, y - 6, 5, 11, 0xf9ce);
        rect(x - 8, y - 4, 17, 6, 0xf9ce);
        for (int i = 0; i < 8; i++)
            rect(x - i, y + 8 - i, 2 * i + 1, 1, 0xf9ce);
        rect(x - 5, y - 4, 3, 2, WHITE);
        pal_star(x + 12, y - 9, 3, GOLD);
        pal_star(x - 14, y + 4, 2, WHITE);
    }
}

static void pet_page(void) {
    int hour = pet.clock ? pet.local / 60 : 12;
    bool sleep = pet.clock && (hour < 7 || hour >= 23) && !pet.left;
    int lv = pet_level(pet.pal.xp);
    if (top < 36) {
        rect(0, 0, 240, 36, NAVY);
        rect(6, 4, 54, 28, GOLD);
        label(L_BACK, 33, 18, NAVY);
        label(L_PAL0 + pet.which, 116, 18, WHITE);
        char clock[6] = "--:--";
        if (pet.clock) {
            two(clock, hour);
            two(clock + 3, pet.local % 60);
        }
        mono_text(173, 11, clock, 2, GOLD);
    }
    if (top >= 40 && top < 221) {
        box(7, 40, 224, 178, WHITE);
        pal_sky(hour);
        pal_sprite(sleep);
        int mood = pet.left             ? pet.action
                   : sleep              ? 6
                   : pet.pal.water < 25 ? 8
                   : pet.pal.food < 25  ? 7
                   : hour < 10          ? 10
                   : hour >= 20         ? 11
                                        : 0;
        rect(12, 46, 41, 19, NAVY);
        label(L_LEVEL, 26, 55, GOLD);
        label(L_TINY1 + lv, 43, 55, WHITE);
        for (int i = 0; i < lv; i++)
            pal_star(17 + 10 * i, 71, 3, GOLD);
        rect(177, 46, 48, 20, NAVY);
        rect(179, 48, 44, 16, WHITE);
        rect(184, 65, 5, 4, NAVY);
        label(L_MOOD0 + mood, 201, 56, NAVY);
        pal_feedback(mood);
        for (int i = 0; i < 2; i++) {
            int x = i ? 202 : 11;
            rect(x, 108, 25, 38, NAVY);
            rect(x + 2, 110, 21, 34, WHITE);
            label(i ? L_ARR : L_ARL, x + 12, 126, NAVY);
        }
        rect(14, 192, 37, 19, 0xef5f);
        label(pet.close ? L_LENS0 : L_LENS1, 32, 201, NAVY);
        for (int i = 0; i < 4; i++)
            rect(181 + 11 * i, 201, 8, 5, i == pet.which ? BLUE : 0xce9b);
    }
    if (top >= 224 && top < 268) {
        unsigned current = pet.pal.xp - pet_levels[lv],
                 total = lv < 4 ? pet_levels[lv + 1] - pet_levels[lv] : 1;
        int val[] = {pet.pal.food, pet.pal.water, lv == 4 ? 100 : (int)(100u * current / total)};
        for (int i = 0; i < 3; i++) {
            int x = 8 + i * 77, y = 235;
            label(L_FOOD + i, x + 15, y, NAVY);
            char t[4] = "000";
            two(t + 1, val[i]);
            t[0] = val[i] == 100 ? '1' : ' ';
            if (lv == 4 && i == 2)
                label(L_MAXLV, x + 55, y, BLUE);
            else
                mono_text(x + 32, y - 7, t, 2, NAVY);
            rect(x, 246, 69, 11, NAVY);
            rect(x + 2, 248, 65, 7, WHITE);
            rect(x + 2, 248, (65 * val[i] + 50) / 100, 7, (int[]){0xfd04, 0x243f, 0xb215}[i]);
        }
    }
    if (top >= 256) {
        button(7, 267, 70, 43, L_FEED, GOLD);
        button(84, 267, 70, 43, L_WATER, BLUE);
        button(161, 267, 70, 43, L_PAT, WHITE);
    }
}

static unsigned capture(uint8_t *p) {
    pet_snapshot(p);
    return 13;
}

const PanelApp petApp = {.id = PET,
                         .title = L_PET,
                         .render = pet_page,
                         .init = pet_init,
                         .tick = pet_tick,
                         .tap = pet_tap,
                         .snapshot = capture};
#else
bool Studio_Pet(const uint8_t *in, uint8_t *out, uint32_t now) {
    (void)in;
    (void)out;
    (void)now;
    return false;
}
#endif

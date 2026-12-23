#include "panel_fixture.h"

static void request(uint8_t *q, uint32_t minute, unsigned wall, unsigned second, unsigned action,
                    const uint8_t *save) {
    memset(q, 0, 24);
    memcpy(q, "R3:PET", 6);
    q[6] = action | (save ? 128 : 0);
    memcpy(q + 7, &minute, 4);
    q[11] = wall;
    q[12] = wall >> 8;
    q[13] = second;
    if (save)
        memcpy(q + 14, save, 10);
}

static void check_values(unsigned food, unsigned water, unsigned xp) {
    assert(pet.pal.food == food && pet.pal.water == water && pet.pal.xp == xp);
}

// 模拟主循环消费全部脏行，另行覆盖前帧还在绘制的情形。
static void drain(void) {
    while (Pad_NextRow() >= 0) {
    }
}

static void check_animation(void) {
    uint8_t part[32] = {0};
    pet_init();
    pet_action(3);
    drain();
    pet_tick(39);
    assert(!touch.dirty && !pet.subframe);
    pet_tick(40);
    assert(pet.phase == 0 && pet.subframe == 1 && pet.left == 11);
    assert(Pad_NextRow() == 40 && Pad_HasDirtyRows());
    pet_tick(120);
    assert(pet.subframe == 1 && Pad_NextRow() == 48);
    drain();
    assert(!Pad_HasDirtyRows());
    pet_tick(120);
    assert(pet.phase == 0 && pet.subframe == 3 && pet.left == 11);
    assert(Studio_Chunk(0, 0, part) && part[8] == 2);
    drain();
    pet_tick(160);
    assert(pet.phase == 1 && !pet.subframe && pet.left == 10);
    // 第二包必须仍是 120 ms 时刻的快照，即使活跃姿势已经改变。
    assert(Studio_Chunk(1, part[7], part) && part[9] == 11 && part[14] == 3);
    drain();
    pet_tick(1759);
    assert(pet.left == 1 && pet.subframe == 3);
    drain();
    pet_tick(1760);
    assert(!pet.left && pet.phase == 11);
    drain();
    pet_tick(7680);
    assert(!pet.phase && !pet.subframe);
    drain();
    pet.frameStart = UINT32_MAX - 19u;
    pet_tick(20);
    assert(pet.subframe == 1 && !pet.phase);
    drain();
}

static void check_art(void) {
    Page page = {.rgb = 1};
    uint8_t strip[3840 + 32];
    open_page(PET);
    touch.cal = 3;
    for (unsigned look = 0; look < 8; ++look) {
        pet.which = look / 2;
        pet.close = look % 2;
        for (unsigned step = 0; step < PET_PHASES * PET_SUBFRAMES; ++step) {
            unsigned frame = step / PET_SUBFRAMES;
            pet.phase = frame;
            pet.subframe = step % PET_SUBFRAMES;
            pet.local = (frame < 24) ? 12 * 60 : 0;
            pet.action = frame % 4;
            pet.left = frame % 12;
            for (int y = 40; y < 224; y += 8) {
                memset(strip, 0xab, sizeof strip);
                Page_Render(strip + 16, y, &page);
                for (int i = 0; i < 16; i++)
                    assert(strip[i] == 0xab && strip[3856 + i] == 0xab);
                if (y == 40)
                    assert(strip[16 + 2 * (2 * 240 + 16)] == 255 && strip[17 + 2 * (2 * 240 + 16)] == 255);
            }
        }
    }
}

int main(void) {
    uint8_t q[24], out[10], save[10];
    const uint32_t base = 30000024u;
    memset(mock, 255, sizeof mock);
    Pad_Init();
    open_page(PET);
    request(q, base, 1439, 0, 1, NULL);
    assert(Studio_Pet(q, out, 0));
    check_values(100, 58, 35);
    pet_action(1);
    check_values(100, 58, 35);
    assert(pet.action == 4);
    pet_action(2);
    check_values(100, 93, 70);
    assert(pet.action == 9 && pet_level(70) == 1);
    for (unsigned i = 0; i < 4; i++) {
        pet_action(4 + i);
        assert(pet.which == i);
        check_values(100, 93, 70);
    }
    pet_action(8);
    pet_action(3);
    check_values(100, 93, 70);
    assert(pet.close);
    request(q, base, 1439, 0, 0, NULL);
    assert(Studio_Pet(q, save, 0));
    drain();
    pet_tick(60000);
    assert(pet.local == 0);
    drain();
    pet_tick(36u * 60000);
    assert(pet.local == 35 && !pet.left);
    check_values(97, 89, 70);
    // Simulated power loss: reload once and account for elapsed UTC even across midnight.
    pet_init();
    request(q, base + 36, 35, 0, 0, save);
    assert(Studio_Pet(q, out, 100));
    assert(pet.which == 3 && pet.close);
    check_values(97, 89, 70);
    pet_action(1);
    pet_action(4);
    assert(Studio_Pet(q, out, 101));
    check_values(100, 89, 73);
    assert(!pet.which);
    // Changing the local time zone must not consume food or duplicate earned XP.
    request(q, base + 36, 955, 0, 0, save);
    assert(Studio_Pet(q, out, 101));
    check_values(100, 89, 73);
    pet_init();
    pet_action(5);
    pet_action(1);
    assert(Studio_Pet(q, out, 11));
    assert(pet.which == 1);
    check_values(100, 89, 73);
    pet_init();
    request(q, base + 2000, 650, 0, 0, save);
    assert(Studio_Pet(q, out, 1));
    check_values(0, 0, 70);
    pet.pal.xp = 695;
    pet_action(2);
    check_values(0, 35, 700);
    assert(pet_level(700) == 4);
    pet_init();
    request(q, base, 1439, 59, 0, NULL);
    assert(Studio_Pet(q, out, UINT32_MAX - 499u));
    pet_tick(499);
    assert(pet.local == 1439);
    pet_tick(500);
    assert(pet.local == 0 && pet.utc == base + 1);
    pet_init();
    pet_tick(36 * 60000);
    check_values(62, 54, 0);
    assert(!pet.clock);
    for (int i = 0; i < 8; i++) {
        request(q, base, 1439, 0, 0, save);
        switch (i) {
        case 0:
            q[6] = 9;
            break;
        case 1:
            q[14] = 4;
            break;
        case 2:
            q[15] = 101;
            break;
        case 3:
            q[18] = 3;
            break;
        case 4:
            q[19] = 2;
            break;
        case 5:
            q[13] = 60;
            break;
        case 6:
            q[11]++;
            break;
        case 7:
            memset(q + 20, 0, 4);
            break;
        }
        assert(!Studio_Pet(q, out, 0));
        assert(!pet.clock);
        check_values(62, 54, 0);
    }
    request(q, base, 840, 0, 0, NULL);
    check_animation();
    pet_init();
    assert(Studio_Pet(q, out, 0));
    check_art();
    puts("PASS: one pet, 4 skins, XP cap, UTC decay, simulated restart, pre-sync care, midnight, tick "
         "wrap, invalid saves, 1536 white-matte frames");
    return 0;
}

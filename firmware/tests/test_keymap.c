#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "keymap.h"
static uint8_t msg[26] = "R3:MAP", out[25], report[KEY_REPORT_LEN];

static void readback(void) {
    msg[6] = MAP_READ;
    assert(!Map_Command(msg, out));
    memcpy(msg + 24, out + 17, 2);
}

static unsigned save(void) {
    msg[6] = MAP_WRITE;
    return Map_Command(msg, out);
}

static void commit(void) {
    assert(!save());
    readback();
    assert(!memcmp(msg + 7, out, 17));
}

static void sample(unsigned mask) {
    for (int i = 0; i < 28; i++)
        Keys_Sample(mask);
    assert(Keys_Peek(report));
    Keys_Consume();
}

static void expect(unsigned u) {
    uint8_t bytes[KEY_REPORT_LEN] = {1};
    if (u >= 4 && u <= 0xdd)
        bytes[3 + (u - 4) / 8] = 1u << ((u - 4) % 8);
    if (u >= 0xe0 && u < 0xe8)
        bytes[1] = 1u << (u - 0xe0);
    assert(!memcmp(report, bytes, sizeof bytes));
    assert(Keys_Media() == (u >= 0xe8 ? (1u << (u - 0xe8)) : 0));
}

int main(void) {
    Map_TestReset();
    Map_Init();
    Keys_Reset();
    Keys_Consume();
    readback();
    assert(!memcmp(out, Map_Default, 17));
    memcpy(msg + 7, Map_Default, 17);
    commit();
    assert(!Map_TestWrites());
    static const unsigned matrix[] = {0, 1, 2, 3, 4, 5, 6, 11, 8, 9, 10, 12, 13, 14, 19, 16, 18};
    for (unsigned i = 0; i < 17; i++)
        msg[7 + i] = 4 + i;
    commit();
    assert(save() == 0 && Map_TestWrites() == 8);
    Map_Init();
    readback();
    assert(!memcmp(msg + 7, out, 17));
    for (unsigned i = 0; i < 17; i++) {
        sample(1u << matrix[i]);
        expect(4 + i);
        msg[6] = MAP_POLL;
        assert(!Map_Command(msg, out));
        assert((unsigned)(out[19] | out[20] << 8 | out[21] << 16) == (1u << i));
        assert(out[22] == out[19] && out[23] == out[20] && out[24] == (2 | out[21]));
        assert(save() == MAP_BUSY);
        sample(0);
        expect(0);
    }
    sample(0xfffff);
    assert(report[3] == 255 && report[4] == 255 && report[5] == 1);
    sample(0);
    msg[6] = MAP_POLL;
    assert(!Map_Command(msg, out));
    assert(out[19] == 0 && out[20] == 0 && out[21] == 0 && out[22] == 255 && out[23] == 255 &&
           out[24] == 35);
    assert(!Map_Command(msg, out) && !out[22] && !out[23] && !out[24]);
    sample(1);
    sample(0);
    sample(2);
    sample(0);
    assert(!Map_Command(msg, out) && out[19] == 0 && out[22] == 3 && out[24] == 2);
    msg[8] = 4;
    commit();
    sample(3);
    expect(4);
    sample(2);
    expect(4);
    sample(0);
    expect(0);
    for (unsigned u = 0; u < 256; u++) {
        msg[7] = u;
        if (!Map_Valid(u)) {
            assert(save() == MAP_INVALID);
            continue;
        }
        commit();
        sample(1);
        expect(u);
        sample(0);
        expect(0);
    }
    msg[7] = 0xe0;
    msg[8] = 0xe5;
    msg[9] = 0x29;
    msg[10] = 0xec;
    commit();
    sample(15);
    assert(report[1] == 33 && report[7] == 32 && Keys_Media() == 16);
    sample(0);
    expect(0);
    Keys_Route(true);
    Keys_Consume();
    sample(15);
    expect(0x53);
    sample(0);
    Keys_Route(false);
    Keys_Consume();
    msg[24] ^= 1;
    assert(save() == MAP_STALE);
    readback();
    Map_TestReset();
    Map_Init();
    readback();
    memcpy(msg + 7, Map_Default, 17);
    for (int j = 0; j < 512; j++) {
        msg[7] = 4 + j % 2;
        commit();
    }
    assert(!Map_TestErases());
    msg[7] = 9;
    for (int n = 0; n < 8; n++) {
        Map_TestFail(n);
        assert(save() == MAP_IO);
        Map_Init();
        readback();
        assert(out[0] == 5);
    }
    Map_TestFail(-1);
    commit();
    assert(Map_TestErases() == 9);
    Map_TestCorrupt();
    Map_Init();
    readback();
    assert(out[0] == 5);
    for (int j = 0; j < 1700; j++) {
        msg[7] = 6 + j % 2;
        commit();
        if (j % 91 == 0)
            Map_Init();
    }
    Map_Init();
    readback();
    assert(out[0] == 7);
    memcpy(msg + 7, Map_Default, 17);
    commit();
    Map_Init();
    readback();
    assert(!memcmp(out, Map_Default, 17));
    puts("PASS: 17 physical origins, remapped NKRO, all IDs, duplicate releases, mixed modifiers/media, "
         "calculator, stale/busy, torn writes, corrupt commit and bank rotation");
}

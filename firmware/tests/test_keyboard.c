#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "keyboard.h"
#include "keymap.h"

static uint8_t report[KEY_REPORT_LEN];

static void sample(uint32_t m, unsigned n) {
    while (n--)
        Keys_Sample(m);
}

static void next(uint8_t code, uint32_t press) {
    uint8_t expected[KEY_REPORT_LEN] = {1};
    if (code)
        expected[3 + (code - 4) / 8] = (uint8_t)(1u << ((code - 4) % 8));
    assert(Keys_Peek(report));
    assert(!memcmp(report, expected, sizeof expected));
    assert(Keys_Consume() == press);
}

int main(void) {
    Map_TestReset();
    Map_Init();
    static const uint8_t codes[20] = {0x53, 0x54, 0x55, 0x56, 0x5f, 0x60, 0x61, 0, 0x5c, 0x5d,
                                      0x5e, 0x57, 0x59, 0x5a, 0x5b, 0,    0x62, 0, 0x63, 0x58};
    Keys_Reset();
    next(0, 0);
    assert(Keys_Mode() == KEYS_BALANCED);
    assert(Keys_Profile(KEYS_OFFICE));
    unsigned led = 0;
    for (unsigned i = 0; i < 20; ++i) {
        uint32_t bit = 1u << i;
        sample(bit, 4);
        sample(0, 1);
        sample(bit, 4);
        assert(!Keys_Peek(report));
        sample(bit, 2);
        if (!codes[i]) {
            assert(!Keys_Peek(report));
            sample(0, 6);
            continue;
        }
        assert(Keys_Peek(report)); /* Endpoint busy: no consume, no lost release. */
        sample(bit, 100);
        sample(0, 4);
        sample(bit, 1);
        sample(0, 6);
        next(codes[i], 1u << led);
        next(0, 0);
        assert(!Keys_Peek(report));
        ++led;
    }
    assert(led == 17);
    /* All possible held sets, using the PCB matrix as the input and an
       independent USB usage table as the oracle. Gray code toggles one key
       per step and checks partial releases across the old six-key limit. */
    _Static_assert(KEY_REPORT_LEN == 31, "descriptor length mismatch");
    uint32_t prior = 0;
    for (uint32_t j = 1; j < (1u << 17); j++) {
        uint32_t held = j ^ (j >> 1), matrix = 0, usages = 0;
        for (unsigned key = 0, slot = 0; slot < 20; slot++)
            if (codes[slot]) {
                if (held & (1u << key)) {
                    matrix |= 1u << slot;
                    usages |= 1u << (codes[slot] - 0x53);
                }
                key++;
            }
        sample(matrix, 6);
        assert(Keys_Peek(report));
        assert(report[0] == 1 && !report[1] && !report[2]);
        uint8_t expected[KEY_REPORT_LEN] = {1};
        for (int i = 0; i < 17; i++)
            if (usages & (1u << i))
                expected[3 + (79 + i) / 8] |= 1u << ((79 + i) % 8);
        assert(!memcmp(report, expected, sizeof expected));
        assert(Keys_Consume() == (held & ~prior));
        prior = held;
    }
    sample(0, 6);
    next(0, 0);
    sample(0xfffff, 6);
    assert(Keys_Peek(report));
    assert(report[12] == 128 && report[13] == 255 && report[14] == 255);
    assert(Keys_Consume() == 0x1ffff);
    sample(0xfffff, 2000);
    assert(!Keys_Peek(report));
    sample(1, 6);
    next(0x53, 0);
    sample(0, 6);
    next(0, 0);
    uint8_t request[32] = {0};
    assert(Keys_StudioVersion(request) == 2);
    memcpy(request + 6, "R3:PERF", 7);
    assert(Keys_StudioVersion(request) == 3);
    memcpy(request + 13, "+17", 3);
    assert(Keys_StudioVersion(request) == 0x31);
    memcpy(request + 16, "+PET", 4);
    assert(Keys_StudioVersion(request) == 0x32);
    memcpy(request + 20, "+MAP", 4);
    assert(Keys_StudioVersion(request) == 0x33);
    memcpy(request + 24, "+MOD", 4);
    assert(Keys_StudioVersion(request) == 0x34);
    for (unsigned i = 0; i < 100; i++) {
        sample(1, 6);
        sample(0, 6);
    }
    while (Keys_Peek(report))
        Keys_Consume();
    assert(report[3] == 0);
    sample(1, 6);
    Keys_Reset();
    next(0, 0);
    assert(!Keys_Peek(report));
    Keys_Route(true);
    assert(!Keys_LocalOnly());
    next(0, 0);
    sample(1u << 19, 6);
    assert(Keys_LocalOnly());
    next(0, 1u << 16);
    Keys_Route(false);
    next(0, 0);
    sample(1u << 19, 10);
    assert(!Keys_Peek(report));
    sample(0, 6);
    next(0, 0);
    sample(1u << 19, 6);
    next(0x58, 1u << 16);
    Keys_Route(true);
    next(0, 0);
    sample(0, 6);
    next(0, 0);
    sample(3, 6);
    assert(!Keys_LocalOnly());
    next(0x53, 3);
    sample(0, 6);
    next(0, 0);
    puts("PASS: mode switch, held-key quarantine, local Enter, host Num Lock");
    puts("PASS: 17 keypad HID reports + ripple origins, 3 holes, bounce, release, all 131072 NKRO masks, "
         "overflow and resume");
}

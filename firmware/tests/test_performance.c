#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "performance.h"
#include "keymap.h"
static uint8_t buf[115];

static uint32_t d32(int i) {
    uint32_t n;
    memcpy(&n, buf + i, 4);
    return n;
}

static uint16_t d16(int i) {
    uint16_t n;
    memcpy(&n, buf + i, 2);
    return n;
}

static void get(void) {
    uint8_t tx[32] = {0};
    assert(Perf_Read(0, 0, tx) && tx[8] == 5);
    uint8_t id = tx[7];
    memcpy(buf, tx + 9, 23);
    assert(!Perf_Read(1, id + 1, tx));
    for (int i = 1; i < 5; i++) {
        assert(Perf_Read(i, id, tx));
        memcpy(buf + 23 * i, tx + 9, 23);
    }
    assert(!Perf_Read(5, id, tx));
}

static void key(unsigned mask, uint32_t now) {
    Keys_SampleAt(mask, now);
}

static void up(uint32_t now) {
    key(0, now);
    key(0, now + 4999);
    uint8_t b[KEY_REPORT_LEN];
    assert(!Keys_Peek(b));
    key(0, now + 5000);
    assert(Keys_Peek(b));
    assert(Keys_Consume() == 0);
}

int main(void) {
    Map_TestReset();
    Map_Init();
    uint8_t b[KEY_REPORT_LEN];
    Keys_Reset();
    Keys_Consume();
    assert(Keys_Mode() == 1 && Keys_Period() == 250);
    assert(!Perf_Command(4));
    for (unsigned mode = 0; mode < 3; ++mode) {
        assert(Perf_Command(mode));
        unsigned dt = Keys_Period(), delay = mode == 0 ? 5000 : mode == 1 ? 1000 : 0;
        uint32_t base = 0xfffff850u;
        for (unsigned i = 0; i <= 1000000; i += dt)
            Perf_Scan(base + i, base + i + 56, 0);
        key(3, base);
        assert(!Perf_Command(1));
        if (delay) {
            key(3, base + delay - 1);
            assert(!Keys_Peek(b));
            key(3, base + delay);
        }
        assert(Keys_Peek(b) && b[12] == 128 && b[13] == 1);
        Perf_Arm(base + delay + 250);
        assert(Keys_Consume() == 3);
        Perf_Complete(base + delay + 1000);
        Perf_Complete(base + delay + 1100);
        get();
        assert(buf[0] == mode && d16(1) == 1000000 / dt && d16(3) == 0 && d16(5) == 56);
        assert(d16(15) == 2 && d32(17) == delay + 1000 && d32(21) == delay + 1000 &&
               d32(25) == delay + 1000);
        assert(d32(29) == delay && d32(33) == 250 && d32(37) == 750);
        assert(d16(41 + 2 * ((delay + 1000) / 1000)) == 2);
        key(0, base + 12000);
        key(3, base + 14800);
        assert(!Keys_Peek(b));
        up(base + 18000);
    }
    get();
    assert(d16(65) == 2 && d16(75) == 2 && d16(85) == 2);
    assert(Perf_Command(3));
    get();
    assert(d16(15) == 0 && d16(75) == 2);
    /* Last 256 have exactly the latencies 1 .. 256 microseconds. */
    for (unsigned i = 0; i <= 256; i++) {
        uint32_t t = i * 10000;
        key(1, t);
        Perf_Arm(t);
        Keys_Consume();
        Perf_Complete(t + (i ? i : 9000));
        up(t + 900);
    }
    get();
    assert(d16(15) == 256 && d32(17) == 129 && d32(21) == 244 && d32(25) == 256 && d16(41) == 256);
    assert(Perf_Command(KEYS_BALANCED));
    assert(Perf_Command(3));
    key(1, 0);
    key(0, 500);
    key(1, 900);
    key(1, 1800);
    assert(!Keys_Peek(b));
    key(1, 1900);
    assert(Keys_Peek(b));
    Perf_Arm(2000);
    Keys_Consume();
    Perf_Complete(2570);
    up(3500);
    get();
    assert(d16(15) == 1 && d32(29) == 1900 && d32(17) == 2570);
    key(1, 21000);
    key(1, 22000);
    Perf_Arm(22001);
    Keys_Consume();
    Perf_Abort();
    Perf_Complete(22200);
    up(23000);
    Keys_Route(true);
    Keys_Consume();
    key(2, 31000);
    key(2, 32000);
    Perf_Arm(33000);
    Keys_Consume();
    Perf_Complete(34000);
    up(35000);
    get();
    assert(d16(15) == 1);
    Keys_Route(false);
    Keys_Consume();
    assert(Perf_Command(3));
    key(0xfffff, 40000);
    key(0xfffff, 41000);
    assert(Keys_Peek(b));
    Perf_Arm(41200);
    assert(Keys_Consume() == 0x1ffff);
    Perf_Complete(41800);
    get();
    assert(d16(15) == 17 && d32(17) == 1800 && d16(43) == 17);
    key(0, 42000);
    key(0, 47000);
    assert(Keys_Consume() == 0);
    get();
    assert(d16(15) == 17);
    puts("PASS: 17 simultaneous timing samples and no duplicate on release");
    puts("PASS: 3 profiles, thresholds, bounce, held-key guard, USB completion, wrap, chords, P95, local "
         "filtering, 256-sample eviction");
}

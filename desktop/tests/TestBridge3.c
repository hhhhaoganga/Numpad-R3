#include "usb/commands.h"
#include "panel/inspector.h"
#include "cal_store.h"

bool Cal_Load(uint16_t p[6]) {
    (void)p;
    return false;
}

bool Cal_Append(const uint16_t p[6]) {
    (void)p;
    return false;
}

#include "performance.h"
#include "keymap.h"

/* 首包同时锁存真实面板像素。后续 USB 分包仍然推进时间，不比较两个时刻的姿势。 */
static uint8_t frozen[320 * 480];

/* Host-only test transport, never bundled. */
__declspec(dllexport) int Bridge(uint8_t *rx, uint8_t *tx) {
    static int first = 1;
    static unsigned now = 0;
    if (first) {
        Map_TestReset();
        Map_Init();
        Keys_Reset();
        Keys_Consume();
        Pad_Init();
        touch.cal = 3;
        panel.saved = true;
        first = 0;
    }
    while (Pad_NextRow() >= 0) {
    }
    now += 20;
    Pad_Tick(now);
    memset(tx, 0, 32);
    memcpy(tx, rx, 6);
    if (rx[0] != 2 || memcmp(rx + 1, "R3\1", 3))
        return 0;
    if (Commands_Run(rx, tx, now) == REPLY_BOARD && rx[4] != R3_CMD_STATUS)
        return 0;
    if (rx[4] == R3_CMD_SNAPSHOT && !rx[6] && !tx[6]) {
        Page p = {.rgb = 1};
        for (unsigned row = 0; row < 320; row += 8)
            Page_Render(frozen + row * 480, row, &p);
    }
    return 1;
}

/* On this side of the simulated HID transport use only real panel state. */
__declspec(dllexport) void Input(int n) {
    if (n == 10) { /* Two non-overlapping taps between polls, including switch 17. */
        for (unsigned j = 0; j < 2; j++) {
            unsigned mask = 1u << (18 * j);
            for (int i = 0; i < 28; i++)
                Keys_Sample(mask);
            Keys_Consume();
            for (int i = 0; i < 28; i++)
                Keys_Sample(0);
            Keys_Consume();
        }
        return;
    }
    if (n == 9) {
        Map_Init();
        return;
    }
    if (n == 8) {
        pet_init();
        open_page(PET);
        return;
    }
    if (n == 7) { /* Deterministic UI fixture, not a hardware measurement. */
        unsigned modes[] = {0, 2, 1};
        for (int m = 0; m < 3; m++) {
            Perf_Command(modes[m]);
            unsigned delay = m == 0 ? 5000 : m == 1 ? 0 : 1000;
            for (unsigned j = 0; j < 128; j++) {
                uint32_t t = 20000 * j, wait = hash32(j + 4) % 420, usb = hash32(j + 9) % 1000;
                Keys_SampleAt(2, t);
                if (delay)
                    Keys_SampleAt(2, t + delay);
                Perf_Arm(t + delay + wait);
                Keys_Consume();
                Perf_Complete(t + delay + wait + usb);
                Keys_SampleAt(0, t + 9200);
                Keys_SampleAt(0, t + 15000);
                Keys_Consume();
            }
        }
        for (unsigned t = 0; t <= 1000000; t += 250)
            Perf_Scan(t + (t == 1000 ? 4 : 0), t + 54, 0);
    }
    if (n == 4) {
        for (unsigned i = 0; i <= 1000000; i += 250)
            Perf_Scan(i, i + 48, 0);
        Keys_SampleAt(2, 100);
        Keys_SampleAt(2, 1100);
        Perf_Arm(1360);
        Keys_Consume();
        Perf_Complete(2000);
        Keys_SampleAt(0, 3500);
        Keys_SampleAt(0, 8500);
        Keys_Consume();
    }
    if (n == 5)
        Keys_SampleAt(2, 10000);
    if (n == 6) {
        Keys_SampleAt(0, 10050);
        Keys_SampleAt(0, 16000);
        Keys_Consume();
        Keys_Consume();
    }
    if (n == 0) {
        for (int i = 0; i < 8; i++)
            Pad_Keys(0x1ffff);
    }
    if (n == 1) {
        Pad_Keys(1u << 4);
        Pad_Keys(1u << 10);
        Pad_Keys(1u << 13);
        Pad_Keys(1u << 16);
    }
    if (n == 2)
        handle_ui((Point){42, 290}, true, 0);
    if (n == 3)
        handle_ui((Point){25, 19}, true, 0);
}

/* Inspect actual dithered wire words after a synthetic Studio write. */
__declspec(dllexport) int CheckRgb(int expected) {
    RgbQ3 frame[17];
    Pad_RestoreLight();
    if (!Pad_Colors(frame))
        return 0;
    for (int i = 0; i < 17; i++)
        for (int k = 0; k < PHASES; k++) {
            uint32_t word = q3_word(frame[i], k, i);
            if ((int)((word >> 16) + ((word >> 8) & 255) + (word & 255)) != expected)
                return 0;
        }
    return 1;
}

__declspec(dllexport) void Reference(uint8_t *frame) {
    memcpy(frame, frozen, sizeof frozen);
}

#include <stdio.h>
#include <assert.h>
#include "panel/inspector.h"
extern uint32_t mock[256][8];
#include "lcd_delta.h"
static uint8_t simulatedLcd[320][480], strip[8][480], payload[8 * 480];

static unsigned update(const char *label) {
    unsigned total = 0;
    int y;
    Page p = {.rgb = 1};
    while ((y = Pad_NextRow()) >= 0) {
        Page_Render(&strip[0][0], y, &p);
        uint32_t changes = Delta_Compare(y, &strip[0][0]);
        while (changes) {
            unsigned x, w = Delta_Span(&changes, &x);
            assert(w && x + w <= 240);
            Delta_Pack(payload, &strip[0][0], x, w);
            total += w * 16 + 11;
            for (unsigned j = 0; j < 8; ++j)
                memcpy(&simulatedLcd[y + j][2 * x], payload + 2 * w * j, 2 * w);
        }
    }
    for (int row = 0; row < 320; row += 8) {
        Page_Render(&strip[0][0], row, &p);
        assert(!memcmp(simulatedLcd[row], strip, sizeof strip));
    }
    printf("%s: %u bytes (including window commands)\n", label, total);
    return total;
}

static void check_uniform_tiles(void) {
    Delta_Reset();
    memset(strip, 0, sizeof strip);
    assert(Delta_Compare(0, &strip[0][0]) == (1u << 30) - 1);
    assert(!Delta_Compare(0, &strip[0][0]));
    // 在最后一块逐像素翻转两个字节之一，每次都必须准确找出它。
    for (int i = 0; i < 128; ++i) {
        uint8_t *p = &strip[i / 16][464 + i % 16];
        *p = 1;
        assert(Delta_Compare(0, &strip[0][0]) == 1u << 29);
        assert(!Delta_Compare(0, &strip[0][0]));
        *p = 0;
        assert(Delta_Compare(0, &strip[0][0]) == 1u << 29);
    }
    // 32 位字都相同，但两个相邻像素不同，不能判作纯色。
    for (int y = 0; y < 8; y++)
        for (int x = 2; x < 16; x += 4)
            strip[y][x] = 1;
    assert(Delta_Compare(0, &strip[0][0]) == 1);
}

static void check_buffers(void) {
    static LcdStrips pair;
    uint8_t *write = pair.rows[pair.back];
    memset(write, 0x52, sizeof strip);
    uint8_t *tx = Delta_Submit(&pair, write, 0, LCD_WIDTH);
    assert(tx == write && tx != pair.rows[pair.back]);
    write = pair.rows[pair.back];
    for (unsigned i = 0; i < sizeof strip; i++) {
        write[i] = (uint8_t)i;
        assert(tx[i] == 0x52);
    }
    // 上一次 DMA 已完成。两个离散窗口均需保留当前解码条带。
    for (unsigned x = 0; x <= 160; x += 160) {
        tx = Delta_Submit(&pair, write, x, 80);
        assert(tx != write && write == pair.rows[pair.back]);
        for (unsigned row = 0; row < LCD_ROWS; ++row)
            assert(!memcmp(tx + row * 160, write + 2 * (row * LCD_WIDTH + x), 160));
    }
    assert(Delta_Submit(&pair, write, 0, LCD_WIDTH) == write);
    assert(pair.back == 0);
}

int main(void) {
    check_buffers();
    check_uniform_tiles();
    memset(mock, 255, sizeof mock);
    Pad_Init();
    touch.cal = 3;
    Delta_Reset();
    update("Boot");
    open_page(CALCULATOR);
    update("Home -> calculator");
    calc_key('7');
    assert(update("0 -> 7") < 12000);
    for (const char *ch = "2.5*7=+~31/0=C"; *ch; ch++) {
        calc_key(*ch);
        update("input");
    }
    for (const char *ch = "~999999999.999999/3="; *ch; ch++)
        calc_key(*ch);
    update("signed history");
    open_page(PC);
    update("PC idle");
    uint8_t pc[] = {16, 4, 73, 23, 39};
    assert(Studio_PC(pc, 200));
    update("PC initial");
    pc[0] = 17;
    assert(Studio_PC(pc, 1200));
    assert(update("CPU 16 -> 17") < 12000);
    /* Equal incoming values still shift a rolling trace; a redraw without a
       new sample must not send anything for this flat-colour frame. */
    assert(Studio_PC(pc, 2200));
    assert(update("same values, next history column") > 0);
    dirty(40, 319);
    assert(!update("unchanged history"));
    pc[4] = 40;
    assert(Studio_PC(pc, 3200));
    update("minute");
    pc[0] = 100;
    pc[1] = 10;
    pc[2] = 0;
    assert(Studio_PC(pc, 3500));
    update("variable-width percentages");
    uint8_t packet[] = {71, 60, 39, 15, 29, 0, 26, 12, 20, 0x7f, 0x11, 0x23, 0};
    for (unsigned k = 0; k < 62; k++) {
        packet[0] = (k * 37) % 101;
        packet[1] = (k * 23) % 101;
        packet[5] = k % 60;
        packet[9] = (k * 51) % 255;
        packet[11] = (k * 71) % 255;
        assert(Studio_Metrics(packet, 5000 + k * 1000));
        assert(update("V2 history") < 87000);
    }
    Pad_Tick(73000);
    update("PC expiry");
    open_page(CREST);
    update("emblem");
    open_page(FX);
    update("effects");
    select_fx(RIPPLE);
    update("ripple");
    Pad_Keys(1u << 16);
    update("ripple key");
    Delta_Reset();
    Pad_Refresh();
    assert(update("reprobe") == 154040);
    open_page(PET);
    update("Pet full");
    pet_action(8);
    update("Pet portrait");
    pet_action(5);
    pet_action(3);
    update("Pet pat");
    unsigned intermediate = 0;
    static uint8_t previous[184][480];
    for (int i = 1; i <= 48; i++) {
        memcpy(previous, &simulatedLcd[40], sizeof previous);
        Pad_Tick(73000u + i * 40u);
        update("Pet animation");
        if (pet.subframe && memcmp(previous, &simulatedLcd[40], sizeof previous))
            ++intermediate;
    }
    assert(intermediate > 0);
    printf("Pet: %u distinct intermediate updates out of 36\n", intermediate);
    pet_action(1);
    update("Pet feed");
    pet_action(2);
    update("Pet level");
    puts("PASS: partial updates match full RGB565 renders");
}

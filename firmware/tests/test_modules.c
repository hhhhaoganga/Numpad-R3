#include <assert.h>
#include <stdio.h>
#include "panel/inspector.h"
#include "usb/commands.h"
#include "keymap.h"
#include "cal_store.h"

bool Cal_Load(uint16_t p[6]) {
    (void)p;
    return false;
}

bool Cal_Append(const uint16_t p[6]) {
    (void)p;
    return false;
}

static int change(unsigned bits, unsigned rev) {
    uint8_t rx[32] = {0}, tx[32] = {0};
    rx[4] = R3_CMD_MODULES;
    memcpy(rx + 6, R3_TAG_MODULES, 6);
    rx[12] = 1;
    rx[13] = bits;
    rx[14] = bits >> 8;
    rx[15] = bits >> 16;
    rx[16] = rev;
    rx[17] = rev >> 8;
    assert(Commands_Run(rx, tx, 0) == REPLY_CUSTOM);
    assert((tx[7] + 256u * tx[8]) == Modules_Available());
    assert((tx[10] + 256u * tx[11]) == Modules_Enabled());
    return tx[6];
}

int main(void) {
    Map_TestReset();
    Map_Init();
    Keys_Reset();
    Keys_Consume();
    Pad_Init();
    touch.cal = 3;
    assert(Modules_Enabled() == 4095 && Studio_Set(0, CALCULATOR));
    assert(change(0xf00, 0) == MAP_INVALID && change(0xffff, 0) == MAP_INVALID);
    assert(!change(0xa42, 0));
    assert(panel.page == HOME && panel.fx == 1 && !Studio_Set(0, PET));
    assert(App_Slot(0)->id == PC && App_Slot(1)->id == CREST && !App_Slot(2));
    handle_ui((Point){155, 163}, true, 0);
    assert(panel.page == CREST);
    assert(!Studio_Fx(0, 0));
    assert(Studio_Fx(8, 0));
    Pad_Tick(4401);
    assert(panel.fx == 6);
    Pad_Tick(8802);
    assert(panel.fx == 1);
    assert(change(4095, 0) == MAP_STALE);
    assert(!change(0xa42, 1) && Map_Revision() == 1);
    Map_TestFail(4);
    assert(change(4095, 1) == MAP_IO);
    Map_TestFail(-1);
    Map_Init();
    Pad_Init();
    Modules_Restore(Map_DisabledModules());
    assert(Modules_Enabled() == 0xa42);
    assert(!change(1, 1) && !App_Slot(0));
    assert(!change(4095, 2));
    for (unsigned mask = 1; mask <= 4095; mask++) {
        if (!(mask & 255))
            continue;
        Modules_Restore(~mask);
        assert(Modules_Enabled() == mask);
        for (int d = -1; d < 2; d += 2)
            for (int j = 0; j < 8; j++)
                assert(Effect_Allowed(Effect_Step(j, d)));
    }
    puts("PASS: masks, persistence, torn write, fallback, menu and carousel");
}

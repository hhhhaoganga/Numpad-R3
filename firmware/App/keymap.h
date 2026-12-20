#pragma once
#include "keyboard.h"

/* All wire and stored slots are in the top-view order of Studio, not LED order. */
enum {
    MAP_READ = 0,
    MAP_WRITE = 1,
    MAP_POLL = 2,
    MAP_BUSY = 2,
    MAP_INVALID = 3,
    MAP_IO = 4,
    MAP_STALE = 5
};

extern const uint8_t Map_Default[KEY_COUNT];
void Map_Init(void);
uint8_t Map_Code(unsigned physical);
uint8_t Map_Command(const uint8_t request[26], uint8_t reply[25]);
bool Map_Valid(unsigned code);
#ifdef HOST_TEST
void Map_TestReset(void);
void Map_TestFail(int after);
unsigned Map_TestWrites(void);
unsigned Map_TestErases(void);
void Map_TestCorrupt(void);
#endif
uint32_t Map_DisabledModules(void);
uint16_t Map_Revision(void);
uint8_t Map_SaveModules(uint32_t disabled, uint16_t expected);

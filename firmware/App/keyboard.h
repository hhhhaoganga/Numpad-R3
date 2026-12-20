#pragma once
#include <stdint.h>
#include "r3_protocol.h"
#include <stdbool.h>

enum { KEY_COUNT = R3_KEY_COUNT, KEY_REPORT_LEN = R3_USB_KEYBOARD_LENGTH };

enum { KEYS_OFFICE = 0, KEYS_BALANCED = 1, KEYS_FAST = 2, KEYS_MODES = 3 };

/* One observation per accepted key-down, never an identity or key code. */
typedef struct {
    uint32_t accepted, first[KEY_COUNT];
    uint8_t count;
} PressTiming;

/* Extra capability is only returned to a client that explicitly asks for it.
 * Existing Studio 2/3 clients still get their original version codes. */
uint8_t Keys_StudioVersion(const uint8_t request[32]);
bool Keys_Idle(void);
/* Return the largest simultaneous chord on a rising edge since the last poll. */
uint8_t Keys_Physical(uint32_t *held, uint32_t *pressed, bool capture);
uint8_t Keys_Media(void);
void Keys_Reset(void);
void Keys_Route(bool local);
bool Keys_LocalOnly(void);
void Keys_SampleAt(uint32_t matrix, uint32_t now_us);
bool Keys_Profile(unsigned mode);
unsigned Keys_Mode(void);
unsigned Keys_Period(void);
uint32_t Keys_Overflows(void);
void Keys_Timing(PressTiming *timing);
bool Keys_Peek(uint8_t report[KEY_REPORT_LEN]);
uint32_t Keys_Consume(void);
#ifdef HOST_TEST
void Keys_Sample(uint32_t matrix);
#endif

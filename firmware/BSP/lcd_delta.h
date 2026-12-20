#pragma once
#include "display.h"
/* Input is one full RGB565 strip, in display wire order. */
void Delta_Reset(void);
uint32_t Delta_Compare(unsigned y, const uint8_t *strip);
unsigned Delta_Span(uint32_t *changed, unsigned *x);
void Delta_Pack(uint8_t *out, const uint8_t *strip, unsigned x, unsigned width);

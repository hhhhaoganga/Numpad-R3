#pragma once
#include <stdint.h>
#include <stdbool.h>
void Touch_Init(void);
bool Touch_Irq(void);
bool Touch_Poll(bool *down, uint16_t *x, uint16_t *y);
void Touch_Report(uint8_t *tx);

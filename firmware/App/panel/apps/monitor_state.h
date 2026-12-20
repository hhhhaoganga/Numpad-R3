#pragma once
#include "panel/private.h"
/* One-second history. Rates in decimal kbit/s: 12 mantissa + 4 exponent bits. */
#define HIST 60

typedef struct {
    uint8_t cpu, gpu, ram, rx_lo, rx_hi, tx_lo, tx_hi;
} Sample;

typedef struct {
    uint8_t year, month, day, hour, minute, second, count;
    Sample row[HIST];
} Timeline;

extern Timeline chart;
void append_sample(const uint8_t *p);

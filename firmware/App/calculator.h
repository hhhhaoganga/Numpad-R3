#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { CALC_OK, CALC_ZERO, CALC_RANGE };

typedef struct {
    int64_t lhs;
    char value[19], first[19], second[19];
    char op, applied;
    uint8_t error;
    bool waiting, result;
} Calculator;

void Calc_Reset(Calculator *c);
void Calc_Input(Calculator *c, char key);

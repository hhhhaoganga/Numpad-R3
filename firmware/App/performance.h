#pragma once
#include "keyboard.h"
void Perf_Scan(uint32_t start, uint32_t finish, unsigned skipped);
void Perf_Arm(uint32_t submit);
void Perf_Complete(uint32_t now);
void Perf_Abort(void);
void Perf_ResetScan(void);
bool Perf_Command(unsigned action);
bool Perf_Read(unsigned index, unsigned id, uint8_t *tx);

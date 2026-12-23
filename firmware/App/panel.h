#pragma once
#include <stdbool.h>
#include "dither.h"
#include <stdint.h>

typedef struct {
    uint16_t id;
    uint8_t usb, locks, bars, rgb;
} Page;

void Page_Render(uint8_t *pixels, unsigned y, const Page *p);
void Pad_Init(void);
void Pad_Sample(bool pressed, bool valid, uint16_t u, uint16_t v, uint32_t now);
void Pad_Tick(uint32_t now);
void Pad_Recalibrate(void);
bool Pad_IsCalculator(void);
#ifdef R3_CAST_LAB
bool Pad_CanCast(void);
void Pad_EndCast(void);
#endif
void Pad_Refresh(void);
void Pad_Keys(uint32_t presses);
void Pad_RestoreLight(void);
bool Pad_HasDirtyRows(void);
int Pad_NextRow(void);
bool Pad_Colors(RgbQ3 *grb);
void Pad_Report(uint8_t *tx);

bool Studio_Pet(const uint8_t *in, uint8_t *out, uint32_t now);
void Studio_Report(uint8_t *tx);
bool Studio_PC(const uint8_t *v, uint32_t now);
bool Studio_Fx(uint8_t n, uint32_t now);

bool Studio_Metrics(const uint8_t *v, uint32_t now);
bool Studio_Set(uint8_t field, uint8_t n);
bool Studio_Chunk(uint8_t index, uint8_t id, uint8_t *tx);
bool Studio_Waves(uint8_t index, uint8_t id, uint8_t *tx);
void Studio_Echo(uint8_t *out);

/* 设置从配置日志恢复。调用者负责持久化；屏幕层不接触片上 Flash。 */
uint32_t Modules_Available(void);
uint32_t Modules_Enabled(void);
void Modules_Restore(uint32_t disabled);
bool Modules_Allowed(unsigned page);

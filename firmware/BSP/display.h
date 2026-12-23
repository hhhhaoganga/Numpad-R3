#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { LCD_WIDTH = 240, LCD_HEIGHT = 320, LCD_ROWS = 8 };

bool Display_Init(uint16_t *id);
bool Display_Service(void);
bool Display_Busy(void);
#ifdef R3_CAST_LAB
// 只在前台获取；每次提交后重新取指针，保证不修改 DMA 正在发送的那一块。
uint8_t *Display_BackBuffer(void);
#endif
bool Display_Start(unsigned y, unsigned x, unsigned width, const uint8_t *data);

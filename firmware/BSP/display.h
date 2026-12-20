#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { LCD_WIDTH = 240, LCD_HEIGHT = 320, LCD_ROWS = 8 };

bool Display_Init(uint16_t *id);
bool Display_Service(void);
bool Display_Busy(void);
bool Display_Start(unsigned y, unsigned x, unsigned width, const uint8_t *data);

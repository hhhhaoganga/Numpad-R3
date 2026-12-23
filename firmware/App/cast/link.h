#pragma once
#include <stdbool.h>
#include <stdint.h>

// 单一生产者（USB OUT 中断）、单一消费者（前台）。端点在队列满时 NAK。
enum { CAST_PACKET = 64, CAST_TIMEOUT = 2000 };

enum { CAST_STOPPED, CAST_ACTIVE, CAST_INPUT_ERROR, CAST_TIMEOUT_ERROR, CAST_LOCAL_EXIT, CAST_LCD_ERROR };

void CastUsb_Attach(void);
bool CastUsb_WaitRelease(uint32_t matrix);
void CastUsb_Stop(uint8_t reason);
uint32_t CastUsb_Poll(uint32_t now, uint16_t *session);
unsigned CastUsb_Take(uint32_t generation, uint8_t *dest);
void CastUsb_Ack(uint32_t generation, uint32_t frame);

// 在 LCD 服务之后调用。投屏期间只使用现有条带和 DMA，保持按键、触摸和灯光调度。
bool Cast_Active(void);
void Cast_Touch(bool down);
bool Cast_Service(uint32_t now, bool allowed, uint8_t *strip, uint32_t *frames, bool *owned);

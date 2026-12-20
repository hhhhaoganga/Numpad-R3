#pragma once
#include <stdint.h>
#include <stdbool.h>
/* 由 CubeMX 用户区调用，不能阻塞或从 ISR 执行应用层命令。 */
void Hid_OnResetIsr(void);
void Hid_OnLedsIsr(uint8_t mask);
void Hid_OnCommandIsr(const uint8_t *packet);
void Hid_OnTransferIsr(void);
bool Hid_SampleMatrixIsr(void);
/* 主循环入口。 */
typedef void (*BoardCommand)(const uint8_t *rx, uint8_t *reply);
void Hid_ServiceKeys(bool local);
void Hid_ServiceCommands(BoardCommand handle);
uint8_t Hid_Locks(void);
uint32_t Hid_LedEvents(void);

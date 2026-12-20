#pragma once
#include <stdint.h>
#include "r3_protocol.h"

/* 自定义数据、通用板状态和需 HAL 处理三者互斥，禁止二次覆盖载荷。 */
typedef enum { REPLY_CUSTOM, REPLY_STATUS, REPLY_BOARD } ReplyKind;

ReplyKind Commands_Run(const uint8_t *rx, uint8_t *tx, uint32_t now);

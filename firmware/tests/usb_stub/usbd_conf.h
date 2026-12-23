#pragma once
// 主机测试保留 ST USB 的真实结构体和函数签名，只替换 MCU 设备依赖。
#include <stdint.h>
#include <stddef.h>
#define __IO volatile
#define __PACKED __attribute__((packed))
#define USBD_CLASS_BOS_ENABLED 1
#define USBD_MAX_NUM_INTERFACES 1
#define USBD_CUSTOMHID_OUTREPORT_BUF_SIZE 32
#define CUSTOM_HID_EPOUT_SIZE 32
#define CUSTOM_HID_EPIN_SIZE 32
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t delay);
#define __STATIC_INLINE static inline

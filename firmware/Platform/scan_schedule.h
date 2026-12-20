#pragma once
#include <stdint.h>

/* TIM2 是 1 MHz 的自由运行计数器。周期只能是 250 或 1000 us。
 * 根据上一次比较值而非 ISR 入口定相；错过的槽计数但不补采样。
 * 保留 4 us 给 CCR/SR 写入，不在 IRQ 里自旋等下一个槽。无符号差支持回绕。 */
typedef struct {
    uint32_t compare_us, missed;
} ScanDeadline;

static inline ScanDeadline Scan_Next(uint32_t previous, uint32_t now, uint32_t period_us) {
    const uint32_t elapsed = now - previous;
    const uint32_t guard_us = 4;
    uint32_t missed = elapsed / period_us;
    uint32_t remaining = period_us - (elapsed - missed * period_us);
    if (remaining <= guard_us) {
        missed++;
        remaining += period_us;
    }
    return (ScanDeadline){now + remaining, missed};
}

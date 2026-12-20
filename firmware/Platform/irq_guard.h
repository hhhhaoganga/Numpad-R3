#pragma once
#include <stdint.h>

/* 只在短小的元数据交换中使用；禁止在临界区等待、写 Flash、绘制界面。
 * 恢复调用者的屏蔽状态，不能将退出临界区等同于开中断。 */
typedef uint32_t IrqState;
#ifdef HOST_TEST
/* 单线程测试替身；只验证嵌套语义，不模拟真实抢占。 */
static IrqState simulated_primask;

static inline IrqState Irq_Save(void) {
    IrqState previous = simulated_primask;
    simulated_primask = 1;
    return previous;
}

static inline void Irq_Restore(IrqState previous) {
    simulated_primask = previous;
}
#else
#include "stm32f4xx.h"

static inline IrqState Irq_Save(void) {
    IrqState previous = __get_PRIMASK();
    __disable_irq();
    __DMB();
    return previous;
}

static inline void Irq_Restore(IrqState previous) {
    __DMB();
    __set_PRIMASK(previous);
}
#endif

#include "scan_schedule.h"
#include "runtime.h"
#include "irq_guard.h"
#include "main.h"
#include "usb/hid_transport.h"
#include "keyboard.h"
#include "performance.h"

/* R3: APB1 /2 with x2 timer clock. TIM2 free-runs at 1 MHz. CC1 is
 * internal only: no GPIO ownership and no change to SysTick or RGB TIM1. */
void Scan_TimerInit(void) {
    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->CR1 = 0;
    TIM2->DIER = 0;
    TIM2->PSC = HAL_RCC_GetPCLK1Freq() * 2u / 1000000u - 1u;
    TIM2->ARR = 0xffffffffu;
    TIM2->CCMR1 = 0;
    TIM2->CCER = 0;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->SR = 0;
    TIM2->CCR1 = Keys_Period();
    HAL_NVIC_SetPriority(TIM2_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
    TIM2->DIER = TIM_DIER_CC1IE;
    TIM2->CR1 = TIM_CR1_CEN;
}

/* 入口只负责确认来源、重装比较寄存器和触发一次定时采样。 */
void TIM2_IRQHandler(void) {
    if (!(TIM2->SR & TIM_SR_CC1IF))
        return;
    const uint32_t start = TIM2->CNT;
    const uint32_t period = Keys_Period();
    IrqState mask = Irq_Save();
    ScanDeadline deadline = Scan_Next(TIM2->CCR1, TIM2->CNT, period);
    TIM2->CCR1 = deadline.compare_us;
    TIM2->SR = ~TIM_SR_CC1IF;
    __DSB();
    Irq_Restore(mask);
    if (Hid_SampleMatrixIsr())
        Perf_Scan(start, TIM2->CNT, deadline.missed);
}

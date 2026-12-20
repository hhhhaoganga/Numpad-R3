#include "rgb.h"
#include "tim.h"
#include "irq_guard.h"

/* CH1N by itself: non-inverting. On-board validated 96 MHz, 120 ticks. */
enum { ONE = 60, ZERO = 30, LATCH = 320, SLOTS = RGB_COUNT * 24 + LATCH };

#include "dither.h"

/* One DMA transaction contains an entire 8-phase cycle. Normal mode,
 * never circular: at a fault the last slot holds the line low. Three
 * banks ensure foreground writes never race DMA/ISR ownership changes. */
enum { BANKS = 3 };

_Static_assert(SLOTS *PHASES < 65536, "NDTR limit");

typedef struct {
    uint16_t words[PHASES][SLOTS];
    bool repeat;
} Bank;

static Bank banks[BANKS];
static volatile int active = -1, pending = -1;
static volatile bool failed;
static volatile uint32_t started;

static void fault(DMA_HandleTypeDef *dma) {
    (void)dma;
    __HAL_TIM_DISABLE_DMA(&htim1, TIM_DMA_UPDATE);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0);
    failed = true;
    pending = active = -1;
}

/* Only from completion callback or in the short publish critical section. */
static void launch(int idx) {
    DMA_HandleTypeDef *d = htim1.hdma[TIM_DMA_ID_UPDATE];
    if (failed || TIM1->CCER != TIM_CCER_CC1NE || TIM1->PSC || TIM1->ARR != 119 || TIM1->CCR1 ||
        !(TIM1->BDTR & TIM_BDTR_MOE) || !(TIM1->CR1 & TIM_CR1_CEN) || (GPIOB->IDR & RGB_3V3_Pin)) {
        fault(d);
        return;
    }
    active = idx;
    started = HAL_GetTick();
    unsigned n = banks[idx].repeat ? PHASES * SLOTS : SLOTS;
    if (HAL_DMA_Start_IT(d, (uint32_t)banks[idx].words, (uint32_t)&TIM1->CCR1, n) != HAL_OK) {
        fault(d);
        return;
    }
    __HAL_TIM_ENABLE_DMA(&htim1, TIM_DMA_UPDATE);
}

static void finished(DMA_HandleTypeDef *d) {
    __HAL_TIM_DISABLE_DMA(&htim1, TIM_DMA_UPDATE);
    int old = active, next = pending;
    pending = -1;
    if (old < 0 || failed || d->Instance->NDTR || d->ErrorCode != HAL_DMA_ERROR_NONE) {
        fault(d);
        return;
    }
    if (next >= 0)
        launch(next);
    else if (banks[old].repeat)
        launch(old);
    else
        active = -1;
}

bool Rgb_Init(void) {
    DMA_HandleTypeDef *dma = htim1.hdma[TIM_DMA_ID_UPDATE];
    if (!dma || HAL_DMA_RegisterCallback(dma, HAL_DMA_XFER_CPLT_CB_ID, finished) != HAL_OK ||
        HAL_DMA_RegisterCallback(dma, HAL_DMA_XFER_ERROR_CB_ID, fault) != HAL_OK)
        return false;
    /* Never enable DMA for an inverted, paired, or stuck-high data output.
       This also protects against accidental polarity changes in CubeMX. */
    if (htim1.Instance != TIM1 || TIM1->CCR1 != 0 || (TIM1->CCER & (TIM_CCER_CC1E | TIM_CCER_CC1NP)) != 0 ||
        HAL_TIMEx_PWMN_Start(&htim1, TIM_CHANNEL_1) != HAL_OK) {
        failed = true;
        return false;
    }
    HAL_Delay(1);
    if (HAL_GPIO_ReadPin(RGB_3V3_GPIO_Port, RGB_3V3_Pin) != GPIO_PIN_RESET) {
        failed = true;
        return false;
    }
    return true;
}

bool Rgb_Service(void) {
    IrqState mask = Irq_Save();
    bool timeout = active >= 0 && HAL_GetTick() - started > 24u;
    if (timeout)
        fault(htim1.hdma[TIM_DMA_ID_UPDATE]);
    Irq_Restore(mask);
    if (timeout)
        HAL_DMA_Abort(htim1.hdma[TIM_DMA_ID_UPDATE]);
    return !failed;
}

bool Rgb_Show(const RgbQ3 grb[RGB_COUNT]) {
    bool fractional = false;
    for (unsigned i = 0; i < RGB_COUNT; ++i) {
        if (!q3_valid(grb[i]))
            return false;
        fractional |= q3_fractional(grb[i]);
    }
    IrqState mask = Irq_Save();
    int idx = 0;
    while (idx == active || idx == pending)
        ++idx;
    Irq_Restore(mask);
    if (failed || idx >= BANKS)
        return false;
    Bank *dst = &banks[idx];
    dst->repeat = fractional;
    for (unsigned k = 0; k < (fractional ? PHASES : 1u); k++) {
        for (unsigned i = 0; i < RGB_COUNT; i++) {
            uint32_t v = q3_word(grb[i], k, i);
            for (unsigned j = 0; j < 24; j++)
                dst->words[k][i * 24 + j] = (v & (0x800000u >> j)) ? ONE : ZERO;
        }
        /* Tail is statically zeroed, never reused for data. */
    }
    __DMB();
    mask = Irq_Save();
    if (!failed) {
        if (active < 0)
            launch(idx);
        else
            pending = idx;
    }
    Irq_Restore(mask);
    return !failed;
}

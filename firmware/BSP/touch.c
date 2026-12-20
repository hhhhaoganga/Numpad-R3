#include "touch.h"
#include "spi.h"

/* R3: display MISO is PB4, touch DOUT is PA1. Borrow only PA5/PB5
   in the foreground after a display strip has fully completed. */
static inline void clk(int h) {
    GPIOA->BSRR = h ? TFT_SCK_Pin : ((uint32_t)TFT_SCK_Pin << 16);
}

static inline void din(int h) {
    GPIOB->BSRR = h ? TFT_SDI_Pin : ((uint32_t)TFT_SDI_Pin << 16);
}

static inline void delay_half(void) {
    for (volatile unsigned i = 0; i < 9; i++)
        __NOP();
}

bool Touch_Irq(void) {
    return !(GPIOA->IDR & T_IRQ_Pin);
}

static uint16_t convert(uint8_t cmd) {
    for (unsigned mask = 128; mask; mask >>= 1) {
        din(cmd & mask);
        delay_half();
        clk(1);
        delay_half();
        clk(0);
    }
    din(0);
    uint32_t v = 0;
    for (int b = 0; b < 16; ++b) {
        delay_half();
        clk(1);
        delay_half();
        v = (v << 1) | !!(GPIOA->IDR & T_DO_Pin);
        clk(0);
    }
    return (v >> 3) & 4095;
}

static uint16_t median(uint16_t a, uint16_t b, uint16_t c) {
    if (a > b) {
        uint16_t t = a;
        a = b;
        b = t;
    }
    return c < a ? a : (c > b ? b : c);
}

/* A0/PENIRQ is telemetry, never a prerequisite for an SPI measurement.
   Only the foreground owns SPI1, and only between completed LCD transfers. */
typedef struct {
    uint16_t x, y, z1, z2;
} Reading;

static struct {
    uint32_t polls, contacts, irqs, skips;
    uint16_t peak, cs_errors;
    uint8_t pulls, clk_errors;
    Reading now;
} diag;

static bool pressed;
static uint32_t am, bm, en;
static const uint32_t mode = 3u << 10, out = 1u << 10;

static bool take_bus(void) {
    if (HAL_SPI_GetState(&hspi1) != HAL_SPI_STATE_READY || (SPI1->SR & SPI_SR_BSY))
        return false;
    HAL_GPIO_WritePin(TFT_CS_GPIO_Port, TFT_CS_Pin, GPIO_PIN_SET);
    am = GPIOA->MODER & mode;
    bm = GPIOB->MODER & mode;
    en = SPI1->CR1 & SPI_CR1_SPE;
    __HAL_SPI_DISABLE(&hspi1);
    clk(0);
    din(0);
    MODIFY_REG(GPIOA->MODER, mode, out);
    MODIFY_REG(GPIOB->MODER, mode, out);
    return true;
}

static void give_bus(void) {
    clk(0);
    din(0);
    MODIFY_REG(GPIOB->MODER, mode, bm);
    MODIFY_REG(GPIOA->MODER, mode, am);
    if (en) {
        __HAL_SPI_ENABLE(&hspi1);
    }
    delay_half();
}

static void cs(bool asserted) {
    HAL_GPIO_WritePin(T_CS_GPIO_Port, T_CS_Pin, asserted ? GPIO_PIN_RESET : GPIO_PIN_SET);
    delay_half();
    delay_half();
    if ((!!(T_CS_GPIO_Port->IDR & T_CS_Pin)) == asserted)
        ++diag.cs_errors;
}

static uint16_t filtered(uint8_t cmd) {
    (void)convert(cmd);
    uint16_t a = convert(cmd), b = convert(cmd), c = convert(cmd);
    return median(a, b, c);
}

static Reading acquire(void) {
    Reading v;
    cs(true);
    v.z1 = filtered(0xb1);
    v.z2 = filtered(0xc1);
    v.x = filtered(0xd1);
    v.y = filtered(0x91);
    (void)convert(0x90); /* PD=00, restore PENIRQ even when no touch */
    cs(false);
    return v;
}

/* Compare the same two conversions with weak internal pulls. Never drive DO.
   A disconnected DO follows both biases, unlike an actively driven data bit. */
static uint8_t check_bias(uint32_t bias) {
    MODIFY_REG(GPIOA->PUPDR, (3u << 2), bias << 2);
    HAL_Delay(1);
    uint8_t r = !!(GPIOA->IDR & T_DO_Pin);
    for (unsigned i = 0; i < 2; ++i) {
        Reading v = acquire();
        if ((v.x | v.y | v.z1 | v.z2) == 0)
            r |= 2;
        if ((v.x & v.y & v.z1 & v.z2) == 4095)
            r |= 4;
        if ((v.x | v.y | v.z1 | v.z2) != 0 && (v.x & v.y & v.z1 & v.z2) != 4095)
            r |= 8;
    }
    return r;
}

void Touch_Init(void) {
    HAL_NVIC_DisableIRQ(T_IRQ_EXTI_IRQn);
    GPIO_InitTypeDef g = {0};
    g.Pin = T_IRQ_Pin;
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(T_IRQ_GPIO_Port, &g);
    g.Pin = T_DO_Pin;
    g.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(T_DO_GPIO_Port, &g);
    pressed = false;
    HAL_GPIO_WritePin(T_CS_GPIO_Port, T_CS_Pin, GPIO_PIN_SET);
    if (!take_bus()) {
        ++diag.skips;
        return;
    }
    /* Both chips deselected during the PA5 and PB5 pad-level self-check. */
    if ((GPIOB->IDR & TFT_CS_Pin) && (GPIOA->IDR & T_CS_Pin)) {
        din(1);
        clk(1);
        delay_half();
        if (!(GPIOA->IDR & TFT_SCK_Pin))
            diag.clk_errors |= 1;
        if (!(GPIOB->IDR & TFT_SDI_Pin))
            diag.clk_errors |= 2;
        clk(0);
        din(0);
        delay_half();
        if (GPIOA->IDR & TFT_SCK_Pin)
            diag.clk_errors |= 4;
        if (GPIOB->IDR & TFT_SDI_Pin)
            diag.clk_errors |= 8;
    } else
        diag.clk_errors |= 16;
    diag.pulls = check_bias(GPIO_PULLUP);
    diag.pulls |= check_bias(GPIO_PULLDOWN) << 4;
    give_bus();
}

bool Touch_Poll(bool *down, uint16_t *x, uint16_t *y) {
    bool irq = Touch_Irq();
    if (irq)
        ++diag.irqs;
    if (!take_bus()) {
        ++diag.skips;
        return false;
    }
    Reading v = acquire();
    give_bus();
    diag.now = v;
    ++diag.polls;
    *x = v.x;
    *y = v.y;
    int pressure = 4095 + v.z1 - v.z2;
    bool sane = v.z1 > 8 && v.z1 < 4095 && v.z2 > v.z1 && v.x > 40 && v.x < 4055 && v.y > 40 && v.y < 4055;
    if (sane && pressure > diag.peak)
        diag.peak = pressure;
    pressed = sane && pressure > (pressed ? 90 : 200);
    *down = pressed;
    if (pressed)
        ++diag.contacts;
    return true;
}

static void put16(uint8_t *p, uint32_t v) {
    p[0] = v;
    p[1] = v >> 8;
}

void Touch_Report(uint8_t *tx) {
    tx[7] = diag.pulls;
    put16(tx + 8, diag.now.x);
    put16(tx + 10, diag.now.y);
    put16(tx + 12, diag.now.z1);
    put16(tx + 14, diag.now.z2);
    put16(tx + 16, diag.peak);
    put16(tx + 18, diag.polls);
    put16(tx + 20, diag.irqs);
    put16(tx + 22, diag.contacts);
    put16(tx + 24, diag.skips);
    put16(tx + 26, diag.cs_errors);
    tx[28] = diag.clk_errors;
    tx[29] = pressed;
    tx[30] = 0x50;
    tx[31] = 1;
}

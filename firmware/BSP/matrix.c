#include "main.h"
#include "matrix.h"

/* R3: switch between ROW and diode anode; diode cathode on COL.
 * CubeMX configures the rows as pull-ups and columns as open drain.
 * Never drive a column actively high. No shared delay timers or SPI pins. */
typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} Pin;

static const Pin columns[] = {{COL1_GPIO_Port, COL1_Pin},
                              {COL2_GPIO_Port, COL2_Pin},
                              {COL3_GPIO_Port, COL3_Pin},
                              {COL4_GPIO_Port, COL4_Pin}};

static inline void settle(void) {
    /* Bounded delay, including at least 384 NOP cycles at 96 MHz. */
    for (unsigned i = 0; i < 96; ++i) {
        __NOP();
        __NOP();
        __NOP();
        __NOP();
    }
}

uint32_t Matrix_Read(void) {
    uint32_t mask = 0;
    for (unsigned c = 0; c < 4; ++c) {
        const Pin col = columns[c];
        col.port->BSRR = (uint32_t)col.pin << 16;
        settle();
        if (!(ROW1_GPIO_Port->IDR & ROW1_Pin))
            mask |= 1u << c;
        if (!(ROW2_GPIO_Port->IDR & ROW2_Pin))
            mask |= 1u << (4 + c);
        if (!(ROW3_GPIO_Port->IDR & ROW3_Pin))
            mask |= 1u << (8 + c);
        if (!(ROW4_GPIO_Port->IDR & ROW4_Pin))
            mask |= 1u << (12 + c);
        if (!(ROW5_GPIO_Port->IDR & ROW5_Pin))
            mask |= 1u << (16 + c);
        col.port->BSRR = col.pin;
        settle(); /* Pull-ups restore rows before the next column. */
    }
    return mask;
}

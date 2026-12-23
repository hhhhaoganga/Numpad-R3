#include "display.h"
#include "spi.h"
#include "lcd_delta.h"
static bool active;
static uint32_t started;
#ifdef R3_CAST_LAB
static LcdStrips pair;

uint8_t *Display_BackBuffer(void) {
    return pair.rows[pair.back];
}
#else
static uint8_t dmaPixels[2 * LCD_WIDTH * LCD_ROWS];
#endif

/* J2 MSP3218 / MSP3217. Keep the touch controller deselected on shared SPI. */
static void select_lcd(GPIO_PinState level) {
    HAL_GPIO_WritePin(TFT_CS_GPIO_Port, TFT_CS_Pin, level);
}

static void dc(GPIO_PinState level) {
    HAL_GPIO_WritePin(TFT_DC_GPIO_Port, TFT_DC_Pin, level);
}

static bool command(uint8_t op, const uint8_t *p, uint16_t len) {
    select_lcd(GPIO_PIN_RESET);
    dc(GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit(&hspi1, &op, 1, 10) == HAL_OK;
    dc(GPIO_PIN_SET);
    if (ok && len)
        ok = HAL_SPI_Transmit(&hspi1, p, len, 10) == HAL_OK;
    select_lcd(GPIO_PIN_SET);
    return ok;
}

/* SPI1 只在两片 CS 都释放且传输结束后改分频。重探时也先恢复低速。 */
static bool lcd_clock(uint32_t divider) {
    if (HAL_SPI_GetState(&hspi1) != HAL_SPI_STATE_READY || (SPI1->SR & SPI_SR_BSY))
        return false;
    hspi1.Init.BaudRatePrescaler = divider;
    return HAL_SPI_Init(&hspi1) == HAL_OK && (SPI1->CR1 & SPI_CR1_BR) == divider;
}

static bool read_id(uint16_t *id) {
    uint8_t op = 0xD3, tx[4] = {0}, rx[4] = {0};
    select_lcd(GPIO_PIN_RESET);
    dc(GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit(&hspi1, &op, 1, 10) == HAL_OK;
    dc(GPIO_PIN_SET);
    if (ok)
        ok = HAL_SPI_TransmitReceive(&hspi1, tx, rx, sizeof rx, 10) == HAL_OK;
    select_lcd(GPIO_PIN_SET);
    *id = (uint16_t)((rx[2] << 8) | rx[3]);
    return ok;
}

bool Display_Init(uint16_t *id) {
    /* Reprobe can be requested while a transfer is pending. */
    if (active) {
        HAL_SPI_Abort(&hspi1);
        active = false;
    }
    select_lcd(GPIO_PIN_SET);
    Delta_Reset();
    HAL_GPIO_WritePin(T_CS_GPIO_Port, T_CS_Pin, GPIO_PIN_SET);
    if (!lcd_clock(SPI_BAUDRATEPRESCALER_16)) // PCLK2 96 MHz / 16：复位、读 ID 和初始化用 6 MHz。
        return false;
    HAL_GPIO_WritePin(TFT_RESET_GPIO_Port, TFT_RESET_Pin, GPIO_PIN_RESET);
    HAL_Delay(15);
    HAL_GPIO_WritePin(TFT_RESET_GPIO_Port, TFT_RESET_Pin, GPIO_PIN_SET);
    HAL_Delay(130);
    if (!read_id(id))
        return false;
    /* An open MISO may read all zeroes/ones. Still test the known module's
       write path in this case. Do not configure an unrelated identified IC. */
    if (*id != 0 && *id != 0xffff && *id != 0x9341)
        return false;

    static const struct {
        uint8_t op, n, bytes[4];
    } setup[] = {
        {0x3A, 1, {0x55}}, /* RGB565 */
        {0x36, 1, {0x48}}, /* portrait, BGR; 0x88 rotates 180 deg */
        {0x2A, 4, {0, 0, 0, 239}},
        {0x11, 0, {0}} /* sleep out */
    };

    for (unsigned i = 0; i < sizeof setup / sizeof setup[0]; ++i)
        if (!command(setup[i].op, setup[i].bytes, setup[i].n))
            return false;
    HAL_Delay(130);
    // 进入显示后，写窗口和像素 DMA 均走 24 MHz。触摸仍由 GPIO 独立产生时钟。
    return command(0x29, NULL, 0) && lcd_clock(SPI_BAUDRATEPRESCALER_4);
}

/* One span at a time. The application can render a strip and service
 * USB/keyboard/RGB while DMA owns dmaPixels. Touch waits until CS is high. */
bool Display_Busy(void) {
    return active;
}

bool Display_Service(void) {
    if (!active)
        return true;
    if (HAL_SPI_GetState(&hspi1) != HAL_SPI_STATE_READY) {
        if (HAL_GetTick() - started < 25u && HAL_SPI_GetError(&hspi1) == HAL_SPI_ERROR_NONE)
            return true;
        HAL_SPI_Abort(&hspi1);
        select_lcd(GPIO_PIN_SET);
        active = false;
        return false;
    }
    select_lcd(GPIO_PIN_SET);
    active = false;
    return HAL_SPI_GetError(&hspi1) == HAL_SPI_ERROR_NONE;
}

bool Display_Start(unsigned y, unsigned x, unsigned width, const uint8_t *data) {
    if (active || !width || y > LCD_HEIGHT - LCD_ROWS || x >= LCD_WIDTH || width > LCD_WIDTH - x)
        return false;
#ifdef R3_CAST_LAB
    uint8_t *dmaPixels = Delta_Submit(&pair, data, x, width);
#else
    Delta_Pack(dmaPixels, data, x, width);
#endif
    unsigned right = x + width - 1, bottom = y + LCD_ROWS - 1;
    const uint8_t columns[] = {x >> 8, x, right >> 8, right};
    const uint8_t rows[] = {y >> 8, y, bottom >> 8, bottom};
    if (!command(0x2A, columns, 4) || !command(0x2B, rows, 4))
        return false;
    uint8_t op = 0x2C;
    select_lcd(GPIO_PIN_RESET);
    dc(GPIO_PIN_RESET);
    bool ok = HAL_SPI_Transmit(&hspi1, &op, 1, 10) == HAL_OK;
    dc(GPIO_PIN_SET);
    started = HAL_GetTick();
    if (ok)
        ok = HAL_SPI_Transmit_DMA(&hspi1, dmaPixels, 2 * width * LCD_ROWS) == HAL_OK;
    if (!ok)
        select_lcd(GPIO_PIN_SET);
    active = ok;
    return ok;
}

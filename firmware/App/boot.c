#include <stdbool.h>
#include "runtime.h"
#include "main.h"
#include "usb_device.h"
#include "usbd_core.h"

extern USBD_HandleTypeDef hUsbDeviceFS;

enum { SYSTEM_ROM = 0x1FFF0000u, ARM_RESET = 0x52443331u, ROM_ONCE = 0x52443332u };

static volatile uint32_t request[2] __attribute__((section(".retained")));
static bool external_reset;

static void remember(uint32_t value) {
    request[0] = value;
    request[1] = ~value;
    __DSB();
}

/* No C code (including a function epilogue) after replacing the stack. */
__attribute__((naked, noreturn)) static void rom_entry(uint32_t sp, uint32_t pc) {
    __asm volatile("msr msp,r0\n movs r2,#0\n msr control,r2\n isb\n cpsie i\n bx r1");
}

void Boot_CheckRequest(void) {
    /* Before HAL_Init, before PLL, SysTick or any peripheral interrupts. */
    uint32_t why = RCC->CSR;
    __HAL_RCC_CLEAR_RESET_FLAGS();
    uint32_t token = request[0];
    bool valid = request[1] == ~token;
    remember(0);
    if (why & (RCC_CSR_PORRSTF | RCC_CSR_BORRSTF | RCC_CSR_IWDGRSTF | RCC_CSR_WWDGRSTF))
        return;
    bool software = (why & RCC_CSR_SFTRSTF) != 0;
    external_reset = !software && (why & RCC_CSR_PINRSTF) != 0;
    if (!valid || !((software && token == ROM_ONCE) || (external_reset && token == ARM_RESET)))
        return;

    /* STM32F411, AN2606 table 84. Read vectors from the factory ROM, not flash. */
    const volatile uint32_t *vectors = (const volatile uint32_t *)SYSTEM_ROM;
    uint32_t sp = vectors[0], pc = vectors[1];
    if ((DBGMCU->IDCODE & 0xfffu) != 0x431u || sp < SRAM_BASE || sp > SRAM_BASE + 128 * 1024u ||
        (sp & 3u) || !(pc & 1u) || pc < SYSTEM_ROM || pc >= SYSTEM_ROM + 29 * 1024u)
        return;
    __disable_irq();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_SYSCFG_REMAPMEMORY_SYSTEMFLASH();
    SCB->VTOR = SYSTEM_ROM;
    __DSB();
    __ISB();
    rom_entry(sp, pc);
}

void Boot_ResetWindow(void) {
    /* Only wait on a pin reset: no delay on ordinary power-up. */
    if (external_reset) {
        remember(ARM_RESET);
        HAL_Delay(650);
        remember(0);
    }
}

void Boot_EnterDfu(void) {
    /* Main-loop only. Disconnect long enough for Windows to remove the HID. */
    USBD_Stop(&hUsbDeviceFS);
    HAL_Delay(180);
    remember(ROM_ONCE);
    NVIC_SystemReset();
}

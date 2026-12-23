#include "runtime.h"
#include "irq_guard.h"
#include "matrix.h"
#ifdef R3_CAST_LAB
#include "cast/link.h"
#endif
#include "keyboard.h"
#include "keymap.h"
#include "performance.h"
#include "display.h"
#include "lcd_delta.h"
#include "touch.h"
#include "rgb.h"
#include "panel.h"
#include "usb_device.h"
#include "usbd_customhid.h"
#include <string.h>

extern USBD_HandleTypeDef hUsbDeviceFS;
#include "usb/hid_transport.h"
#include "usb/commands.h"
_Static_assert(USBD_CUSTOM_HID_REPORT_DESC_SIZE == 128 && CUSTOM_HID_EPIN_SIZE == 32 &&
                   CUSTOM_HID_EPOUT_SIZE == 32 && USBD_CUSTOMHID_OUTREPORT_BUF_SIZE == 32,
               "Check Numpad_R3.ioc USB sizes and user sections");
static volatile uint8_t locks, pending;
static volatile uint32_t usb_session;
static volatile uint32_t usb_events;
static _Alignas(4) uint8_t mailbox[R3_USB_REPORT_LENGTH], tx[R3_USB_REPORT_LENGTH];
static volatile bool scan_enabled;
/* The OTG FIFO reads whole words, but the USB transfer is exactly 31 bytes. */
static _Alignas(4) uint8_t media_tx[4] = {R3_USB_MEDIA_REPORT, 0, 0, 0};
static volatile uint8_t media_sent, media_next;
static _Alignas(4) uint8_t key_tx[(KEY_REPORT_LEN + 3u) & ~3u];
_Static_assert(KEY_REPORT_LEN <= CUSTOM_HID_EPIN_SIZE && KEY_COUNT == (int)RGB_COUNT,
               "R3 keypad report or LED count mismatch");

void Hid_OnResetIsr(void) {
    media_sent = media_next = 0;
    scan_enabled = false;
    Perf_Abort();
    ++usb_session;
    pending = 0;
    locks = 0;
}

bool Hid_SampleMatrixIsr(void) {
    if (!scan_enabled)
        return false;
    uint32_t raw = Matrix_Read();
#ifdef R3_CAST_LAB
    if (CastUsb_WaitRelease(raw))
        raw = 0;
#endif
    if (!scan_enabled)
        return false;
    Keys_SampleAt(raw, TIM2->CNT);
    return true;
}

void Hid_OnTransferIsr(void) {
    /* DataIn() sets IDLE during HAL_PCD_IRQHandler. Only key submissions
       arm timing; vendor replies, setup packets and key-up never add samples. */
    if (!scan_enabled || hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED)
        return;
    USBD_CUSTOM_HID_HandleTypeDef *hid = hUsbDeviceFS.pClassDataCmsit[0];
    if (hid && hid->state == CUSTOM_HID_IDLE)
        Perf_Complete(TIM2->CNT);
}

void Hid_ServiceKeys(bool local) {
    uint32_t pressed = 0;
    IrqState mask = Irq_Save();
    bool configured = hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED;
    USBD_CUSTOM_HID_HandleTypeDef *hid = hUsbDeviceFS.pClassDataCmsit[0];
    static bool linked;

    configured = configured && hid;
    if (!configured && !local) {
        scan_enabled = false;
        Perf_Abort();
    } else {
        if (!scan_enabled || linked != configured) {
            Keys_Reset();
            Perf_Abort();
            Perf_ResetScan();
            scan_enabled = true;
        }
        Keys_Route(local);
        /* Drain changes on report 3 before advancing the physical FIFO again.
           In particular a media tap and its release must never collapse. */
        if (configured && media_next != media_sent) {
            if (hid->state == CUSTOM_HID_IDLE) {
                media_tx[1] = media_next;
                if (USBD_CUSTOM_HID_SendReport(&hUsbDeviceFS, media_tx, 2) == USBD_OK)
                    media_sent = media_next;
            }
        } else if (local && (!configured || Keys_LocalOnly()))
            pressed = Keys_Consume();
        else if (configured && hid->state == CUSTOM_HID_IDLE && Keys_Peek(key_tx)) {
            uint32_t submit = TIM2->CNT;
            if (USBD_CUSTOM_HID_SendReport(&hUsbDeviceFS, key_tx, KEY_REPORT_LEN) == USBD_OK) {
                media_next = Keys_Media();
                Perf_Arm(submit);
                pressed = Keys_Consume();
            }
        }
    }
    linked = configured;
    Irq_Restore(mask);
    if (pressed)
        Pad_Keys(pressed);
}

void Hid_OnLedsIsr(uint8_t mask) {
    locks = mask & 31;
    ++usb_events;
}

void Hid_OnCommandIsr(const uint8_t *packet) {
    /* USB IRQ: copy a single complete command before the HAL re-arms OUT. */
    if (!pending && packet[0] == R3_USB_VENDOR_REPORT && packet[1] == 'R' && packet[2] == '3' &&
        packet[3] == R3_USB_VERSION) {
        memcpy(mailbox, packet, sizeof mailbox);
        __DMB();
        pending = 1;
    }
}

void Hid_ServiceCommands(BoardCommand handle) {
    static bool reply, reboot;
    static uint32_t deadline, session;
    uint8_t rx[32];
    /* A USB reset can interrupt a slow LCD reprobe. Keep a consistent command
       snapshot and never send a reply or reboot on a different connection. */
    IrqState mask = Irq_Save();
    if (session != usb_session || hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED) {
        session = usb_session;
        reboot = reply = false;
    }
    USBD_CUSTOM_HID_HandleTypeDef *hid = hUsbDeviceFS.pClassDataCmsit[0];
    bool ready = hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED && hid && hid->state == CUSTOM_HID_IDLE;
    if (reboot) {
        int32_t elapsed = (int32_t)(HAL_GetTick() - deadline);
        bool enter = ready && elapsed >= 0;
        if (elapsed >= 1000) {
            enter = false;
            reboot = false;
        }
        Irq_Restore(mask);
        if (enter)
            Boot_EnterDfu();
        return;
    }
    if (!pending || !ready) {
        Irq_Restore(mask);
        return;
    }
    if (!reply)
        memcpy(rx, mailbox, sizeof rx);
    Irq_Restore(mask);
    if (!reply) {
        memset(tx, 0, sizeof tx);
        memcpy(tx, rx, 6);
        handle(rx, tx);
        reply = true;
    }
    mask = Irq_Save();
    if (session == usb_session && pending && hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED &&
        USBD_CUSTOM_HID_SendReport(&hUsbDeviceFS, tx, sizeof tx) == USBD_OK) {
        if (tx[R3_FIELD_COMMAND] == R3_CMD_DFU && !tx[6]) {
            reboot = true;
            deadline = HAL_GetTick() + 120;
        }
        pending = 0;
        reply = false;
    }
    Irq_Restore(mask);
}

uint8_t Hid_Locks(void) {
    return locks;
}

uint32_t Hid_LedEvents(void) {
    return usb_events;
}

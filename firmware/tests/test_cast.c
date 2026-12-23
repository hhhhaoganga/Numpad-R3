#include "cast/link.h"
#include "cast/stream.h"
#include "matrix.h"
#include "display.h"
#include "usbd_customhid.h"
#include "usbd_desc.h"
#include "usbd_ctlreq.h"
#include "usbd_ioreq.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

// 真实 USB 分发器、队列和 LCD 服务；只替换 ST 的外设调用和已有 HID。
static uint32_t tick, matrix, frames;
static USBD_HandleTypeDef dev;
static uint8_t desc[18] = {18, 1, 0, 2}, base[41] = {9, 2, 41, 0, 1, 1, 0, 128, 250, 9, 4, 0, 0, 2, 3};
static uint8_t *incoming, *control, strip[CAST_STRIP];
static unsigned received, ctrl_len, forwarded, stalls, starts;
static bool busy, fail, owned;

uint32_t Matrix_Read(void) {
    return matrix;
}

uint32_t HAL_GetTick(void) {
    return tick;
}

void HAL_Delay(uint32_t ms) {
    tick += ms;
}

static uint8_t *device_desc(USBD_SpeedTypeDef speed, uint16_t *len) {
    assert(speed == USBD_SPEED_FULL);
    *len = sizeof desc;
    return desc;
}

static uint8_t *config_desc(uint16_t *len) {
    *len = sizeof base;
    return base;
}

static uint8_t hid(USBD_HandleTypeDef *d, uint8_t idx) {
    assert(d == &dev && idx == 1);
    ++forwarded;
    return USBD_OK;
}

static uint8_t hid_setup(USBD_HandleTypeDef *d, USBD_SetupReqTypedef *r) {
    assert(!r->wIndex);
    return hid(d, 1);
}

USBD_DescriptorsTypeDef FS_Desc = {.GetDeviceDescriptor = device_desc};
USBD_ClassTypeDef USBD_CUSTOM_HID = {
    .Init = hid, .DeInit = hid, .DataOut = hid, .Setup = hid_setup, .GetFSConfigDescriptor = config_desc};

USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *d, uint8_t ep, uint8_t type, uint16_t size) {
    assert(d == &dev && ep == 2 && type == 2 && size == 64);
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *d, uint8_t ep) {
    assert(d == &dev && ep == 2);
    incoming = NULL;
    return USBD_OK;
}

USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *d, uint8_t ep, uint8_t *p, uint32_t n) {
    assert(d == &dev && ep == 2 && !incoming && n == 64);
    incoming = p;
    return USBD_OK;
}

uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *d, uint8_t ep) {
    assert(d == &dev && ep == 2);
    return received;
}

USBD_StatusTypeDef USBD_CtlSendData(USBD_HandleTypeDef *d, uint8_t *data, uint32_t n) {
    assert(d == &dev);
    control = data;
    ctrl_len = n;
    return USBD_OK;
}

void USBD_CtlError(USBD_HandleTypeDef *d, USBD_SetupReqTypedef *r) {
    assert(d == &dev && r);
    ++stalls;
}

bool Display_Busy(void) {
    return busy;
}

bool Display_Start(unsigned y, unsigned x, unsigned width, const uint8_t *data) {
    assert(!busy && x == 0 && width == 240 && y == (starts % 40) * 8 && data == strip);
    assert(data[0] == 0x12 && data[CAST_STRIP - 1] == 0x34);
    if (fail)
        return false;
    busy = true;
    ++starts;
    return true;
}

static uint8_t setup(uint8_t bm, uint8_t cmd, uint16_t value, uint16_t index, uint16_t length) {
    USBD_SetupReqTypedef r = {bm, cmd, value, index, length};
    return USBD_CUSTOM_HID.Setup(&dev, &r);
}

static void session(uint16_t id) {
    assert(setup(0x41, CAST_SET_SESSION, id, 1, 0) == USBD_OK);
}

static void status(uint16_t id, uint8_t reason, uint32_t ack) {
    assert(setup(0xc1, CAST_GET_STATUS, id, 1, 16) == USBD_OK && ctrl_len == 16);
    assert(!memcmp(control, "R3D1", 4) && control[6] == reason && control[7] == 8);
    assert(!memcmp(control + 4, &id, 2) && !memcmp(control + 8, &ack, 4));
    assert(!memcmp(control + 12, "\xf0\0\x40\x01", 4));
}

static void feed(const uint8_t *p, unsigned n) {
    while (n) {
        unsigned size = n > 64 ? 64 : n;
        assert(incoming);
        memcpy(incoming, p, size);
        incoming = NULL;
        received = size;
        assert(USBD_CUSTOM_HID.DataOut(&dev, 2) == USBD_OK);
        p += size;
        n -= size;
    }
}

static void poll(void) {
    assert(Cast_Service(tick, true, strip, &frames, &owned));
}

static void descriptors(void) {
    matrix = 1u | (1u << 19);
    CastUsb_Attach();
    assert(USBD_CUSTOM_HID.Init == hid && desc[2] == 0 && !FS_Desc.GetBOSDescriptor);
    assert(CastUsb_WaitRelease(matrix) && CastUsb_WaitRelease(1) && !CastUsb_WaitRelease(0) &&
           !CastUsb_WaitRelease(matrix));
    matrix = 0;
    CastUsb_Attach();
    CastUsb_Attach();
    assert(desc[2] == 0x10 && desc[3] == 2 && desc[12] == 0x50 && desc[13] == 3);
    uint16_t n;
    uint8_t *cfg = USBD_CUSTOM_HID.GetFSConfigDescriptor(&n);
    const uint8_t extra[] = {9, 4, 1, 0, 1, 255, 0, 0, 0, 7, 5, 2, 2, 64, 0, 0};
    assert(n == 57 && cfg[2] == 57 && cfg[4] == 2 && cfg[5] == 1 && !memcmp(cfg + 9, base + 9, 32) &&
           !memcmp(cfg + 41, extra, 16));
    uint8_t *bos = FS_Desc.GetBOSDescriptor(USBD_SPEED_FULL, &n);
    assert(n == 33 && bos[2] == 33 && bos[4] == 1 && bos[5] == 28 && bos[29] == 178 && bos[31] == 0x50);
    assert(setup(0xc0, bos[31], 0, 7, 10) == 0 && ctrl_len == 10);
    assert(setup(0xc0, bos[31], 0, 7, 65535) == 0 && ctrl_len == 178);
    assert(control[0] == 10 && control[8] == 178 && control[10] == 8 && control[14] == 0 &&
           control[16] == 168);
    assert(control[18] == 8 && control[22] == 1 && control[24] == 160 && control[26] == 20);
    assert(!memcmp(control + 30, "WINUSB\0", 8) && control[46] == 132 && control[50] == 7 &&
           control[52] == 42);
    assert(!memcmp(control + 54, u"DeviceInterfaceGUIDs", 42) && control[96] == 80 &&
           !memcmp(control + 98, CAST_GUID, 80));
    assert(setup(0x41, CAST_SET_SESSION, 1, 0, 0) != 0 && setup(0x41, CAST_SET_SESSION, 1, 2, 0) != 0 &&
           stalls == 2);
    assert(USBD_CUSTOM_HID.Init(&dev, 1) == 0 && incoming && dev.ep_out[2].is_used);
    assert(USBD_CUSTOM_HID.DataOut(&dev, 1) == 0 && setup(0x21, 9, 0, 0, 1) == 0 && forwarded == 3);
}

int main(void) {
    descriptors();
    uint8_t frame[332] = {'R', '3', 'D', '1', 7, 0, 1, 0, 0, 0, 40, 0};
    for (int i = 0; i < 40; i++) {
        const uint8_t part[] = {0, i, 30, CAST_FILL, 2, 0, 0x12, 0x34};
        memcpy(frame + 12 + 8 * i, part, 8);
    }
    session(7);
    status(7, CAST_ACTIVE, 0);
    uint16_t id;
    uint32_t gen = CastUsb_Poll(tick, &id);
    assert(id == 7);
    for (int i = 0; i < 63; ++i)
        feed(frame, 1);
    assert(!incoming); // 队列满必须 NAK，不能覆盖消费者
    uint8_t packet[64];
    assert(CastUsb_Take(gen, packet) == 1 && incoming);
    session(7);
    CastUsb_Ack(gen, 10);
    status(7, CAST_ACTIVE, 0);
    assert(!CastUsb_Take(gen, packet));
    feed(frame, sizeof frame);
    for (int i = 0; i < 40; ++i) {
        busy = false;
        poll();
        assert(owned && busy && starts == (unsigned)i + 1);
        poll();
        poll();
        assert(!frames && starts == (unsigned)i + 1);
    }
    status(7, CAST_ACTIVE, 0);
    busy = false;
    poll();
    status(7, CAST_ACTIVE, 1);
    assert(frames == 1);
    // 第二帧的每行由三个独立窗口组成。故意跨 USB 包拆头；一行只启动一次 DMA。
    uint8_t blocks[12 + 40 * 3 * 8] = {'R', '3', 'D', '1', 7, 0, 2, 0, 0, 0, 120, 0};
    for (unsigned i = 0; i < 120; ++i) {
        uint8_t part[] = {10 * (i % 3), i / 3, 10, CAST_FILL, 2, 0, 0x12, 0x34};
        memcpy(blocks + 12 + i * 8, part, 8);
    }
    feed(blocks, 23);
    poll();
    assert(!busy && starts == 40);
    feed(blocks + 23, sizeof blocks - 23);
    for (unsigned i = 0; i < 40; ++i) {
        busy = false;
        poll();
        poll();
        assert(owned && busy && starts == 41 + i && frames == 1);
    }
    status(7, CAST_ACTIVE, 1);
    busy = false;
    poll();
    status(7, CAST_ACTIVE, 2);
    assert(frames == 2);
    Cast_Touch(true);
    Cast_Touch(false);
    Cast_Touch(true);
    Cast_Touch(true);
    poll();
    assert(owned);
    Cast_Touch(true);
    poll();
    assert(!owned && !Cast_Active());
    status(0, CAST_LOCAL_EXIT, 0);
    tick = UINT32_MAX - 10;
    session(7);
    feed(frame, 19);
    poll();
    tick += 1900;
    status(7, CAST_ACTIVE, 0);
    tick += 1001;
    poll();
    assert(owned);
    tick += 1001;
    poll();
    assert(!owned);
    status(0, CAST_TIMEOUT_ERROR, 0);
    session(8);
    feed(frame, 12);
    poll();
    poll();
    assert(!owned);
    status(0, CAST_INPUT_ERROR, 0);
    session(7);
    assert(Cast_Service(tick, false, strip, &frames, &owned) && !owned);
    session(7);
    fail = true;
    feed(frame, 20);
    assert(!Cast_Service(tick, true, strip, &frames, &owned));
    status(0, CAST_LCD_ERROR, 0);
    session(7);
    feed(frame, 14);
    poll();
    assert(owned);
    assert(!USBD_CUSTOM_HID.DeInit(&dev, 1));
    poll();
    assert(!owned && !incoming);
    puts("PASS: HID fallback, USB descriptors, queue, ACK after DMA, timeout, touch and recovery");
}

#include "cast/link.h"
#include "cast/stream.h"
#include "irq_guard.h"
#include "matrix.h"
#include "usbd_customhid.h"
#include "usbd_desc.h"
#include "usbd_ctlreq.h"
#include "usbd_ioreq.h"
#include <string.h>

// ST 栈仍只注册一个调度器，接口 0 原封不动地转给原 HID。仅接口 1 由 WinUSB 接管。
static USBD_ClassTypeDef hid;
static USBD_HandleTypeDef *volatile device;

enum { OS_REQUEST = 0x50, SLOTS = 64 };

// 当前 ST 栈以 <= USBD_MAX_NUM_INTERFACES 判断接口号，Setup 再精确匹配 0/1。
_Static_assert(CUSTOM_HID_EPOUT_ADDR != CAST_ENDPOINT && USBD_MAX_NUM_INTERFACES >= CAST_INTERFACE,
               "Unexpected ST USB interface layout");
static _Alignas(4) uint8_t config[USB_CUSTOM_HID_CONFIG_DESC_SIZ + 16 + 3];
// 保留描述符的字段分组。尾部给 OTG FIFO 的整字读取留空，不计入协议长度。
// clang-format off
static _Alignas(4) uint8_t bos[36] = {
    5, 15, 33, 0, 1,                          // BOS: one platform capability
    28, 16, 5, 0,
    0xdf, 0x60, 0xdd, 0xd8, 0x89, 0x45, 0xc7, 0x4c,
    0x9c, 0xd2, 0x65, 0x9d, 0x9e, 0x64, 0x8a, 0x9f,
    0, 0, 3, 6, 178, 0, OS_REQUEST, 0
};
static _Alignas(4) uint8_t os[180] = {
    10, 0, 0, 0, 0, 0, 3, 6, 178, 0,         // MS OS 2.0 set
    8, 0, 1, 0, 0, 0, 168, 0,                // first configuration (TinyUSB webusb_serial)
    8, 0, 2, 0, CAST_INTERFACE, 0, 160, 0,   // function subset: only interface 1
    20, 0, 3, 0, 'W','I','N','U','S','B', 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    132, 0, 4, 0, 7, 0, 42, 0,               // REG_MULTI_SZ, name at 54, data at 98
    [96] = 80
};
// clang-format on
_Static_assert(sizeof(u"DeviceInterfaceGUIDs") == 42 && sizeof(CAST_GUID) == 80, "UTF-16 descriptors");

static uint8_t *get_bos(USBD_SpeedTypeDef speed, uint16_t *len) {
    (void)speed;
    *len = 33;
    return bos;
}

static uint8_t *get_config(uint16_t *len) {
    *len = config[2];
    return config;
}

static _Alignas(4) uint8_t reply[16];
static _Alignas(4) uint8_t packets[SLOTS][CAST_PACKET];
static uint8_t sizes[SLOTS];
static volatile unsigned head, tail;
static volatile bool armed;
static volatile uint16_t session;
static volatile uint8_t state;
static volatile uint32_t generation, acknowledged, activity;

// 仅由 USB 中断或持有 irq_guard 的前台调用。投屏只增加 OUT，不挤占 TX FIFO。
static void arm(void) {
    if (device && !armed && (head + 1) % SLOTS != tail) {
        armed = USBD_LL_PrepareReceive(device, CAST_ENDPOINT, packets[head], CAST_PACKET) == USBD_OK;
    }
}

static void reset(uint16_t id, uint8_t reason) {
    session = id;
    state = reason;
    acknowledged = 0;
    // OUT 已挂接时 ST 栈还持有 packets[head]。只丢弃待读数据，不能换掉正在接收的槽。
    tail = head;
    ++generation;
    activity = HAL_GetTick();
    arm();
}

static uint8_t init(USBD_HandleTypeDef *d, uint8_t cfg) {
    uint8_t result = hid.Init(d, cfg);
    if (result != USBD_OK)
        return result;
    if (USBD_LL_OpenEP(d, CAST_ENDPOINT, USBD_EP_TYPE_BULK, CAST_PACKET) != USBD_OK) {
        hid.DeInit(d, cfg);
        return USBD_FAIL;
    }
    d->ep_out[CAST_ENDPOINT].is_used = 1;
    device = d;
    reset(0, CAST_STOPPED);
    return USBD_OK;
}

static uint8_t deinit(USBD_HandleTypeDef *d, uint8_t cfg) {
    if (device) {
        device = NULL;
        armed = false;
        USBD_LL_CloseEP(d, CAST_ENDPOINT);
        d->ep_out[CAST_ENDPOINT].is_used = 0;
    }
    reset(0, CAST_STOPPED);
    return hid.DeInit(d, cfg);
}

static uint8_t data_out(USBD_HandleTypeDef *d, uint8_t ep) {
    if (ep != CAST_ENDPOINT)
        return hid.DataOut(d, ep);
    unsigned len = USBD_LL_GetRxDataSize(d, ep);
    armed = false;
    if (session && len) {
        unsigned next = (head + 1) % SLOTS;
        if (len > CAST_PACKET || next == tail) {
            reset(0, CAST_INPUT_ERROR);
            return USBD_OK;
        }
        sizes[head] = len;
        head = next;
        activity = HAL_GetTick();
    }
    arm();
    return USBD_OK;
}

static uint8_t setup(USBD_HandleTypeDef *d, USBD_SetupReqTypedef *r) {
    if (r->bmRequest == 0xc0 && r->bRequest == OS_REQUEST && r->wIndex == 7 && !r->wValue && r->wLength)
        return USBD_CtlSendData(d, os, r->wLength < 178 ? r->wLength : 178);
    if ((r->bmRequest & 31) != 1 || r->wIndex == 0) {
        if ((r->bmRequest & 0x60) != 0x40)
            return hid.Setup(d, r);
    } else if (r->wIndex == CAST_INTERFACE && device == d) {
        if (r->bmRequest == 0x41 && r->bRequest == CAST_SET_SESSION && !r->wLength) {
            reset(r->wValue, r->wValue ? CAST_ACTIVE : CAST_STOPPED);
            return USBD_OK; // USBD_StdItfReq 负责发送零长状态包
        }
        if (r->bmRequest == 0xc1 && r->bRequest == CAST_GET_STATUS && r->wLength == sizeof reply) {
            if (session && r->wValue == session)
                activity = HAL_GetTick();
            memcpy(reply, "R3D1", 4);
            reply[4] = session;
            reply[5] = session >> 8;
            reply[6] = state;
            reply[7] = CAST_TILE;
            uint32_t frame = acknowledged;
            memcpy(reply + 8, &frame, 4);
            reply[12] = CAST_WIDTH;
            reply[13] = CAST_WIDTH >> 8;
            reply[14] = (uint8_t)CAST_HEIGHT;
            reply[15] = CAST_HEIGHT >> 8;
            return USBD_CtlSendData(d, reply, sizeof reply);
        }
        if (r->bmRequest == 1 && r->bRequest == USB_REQ_SET_INTERFACE && !r->wValue && !r->wLength)
            return USBD_OK;
        if (r->bmRequest == 0x81 && ((r->bRequest == USB_REQ_GET_INTERFACE && r->wLength == 1) ||
                                     (r->bRequest == USB_REQ_GET_STATUS && r->wLength == 2))) {
            reply[0] = reply[1] = 0;
            return USBD_CtlSendData(d, reply, r->wLength);
        }
    }
    USBD_CtlError(d, r);
    return USBD_FAIL;
}

static bool wait_release;

bool CastUsb_WaitRelease(uint32_t matrix) {
    if (wait_release && !matrix)
        wait_release = false;
    return wait_release;
}

void CastUsb_Attach(void) {
    if (USBD_CUSTOM_HID.Init == init)
        return;
    // 实验接口无法枚举时，按住物理 Num + Enter 插线。沿用原始 HID 描述符和版本。
    // GPIO 在 MX_USB_DEVICE_Init 之前已初始化；只在检测到组合键时二次确认。
    const uint32_t chord = 1u | (1u << 19);
    if ((Matrix_Read() & chord) == chord) {
        HAL_Delay(10);
        if ((Matrix_Read() & chord) == chord) {
            wait_release = true;
            return;
        }
    }
    hid = USBD_CUSTOM_HID;
    uint16_t len;
    uint8_t *base = hid.GetFSConfigDescriptor(&len);
    if (len != USB_CUSTOM_HID_CONFIG_DESC_SIZ)
        return;
    const uint8_t extra[] = {9, 4, CAST_INTERFACE, 0, 1,           0xff, 0, 0, 0,
                             7, 5, CAST_ENDPOINT,  2, CAST_PACKET, 0,    0};
    memcpy(config, base, len);
    memcpy(config + len, extra, sizeof extra);
    config[2] = len + sizeof extra;
    config[4] = 2;
    memcpy(os + 54, u"DeviceInterfaceGUIDs", 42);
    memcpy(os + 98, CAST_GUID, 80);
    uint8_t *desc = FS_Desc.GetDeviceDescriptor(USBD_SPEED_FULL, &len);
    desc[2] = 0x10; // bcdUSB 2.10，BOS，不宣告 LPM 或高速能力
    desc[12] = (uint8_t)CAST_BCD_DEVICE;
    desc[13] = CAST_BCD_DEVICE >> 8;
    FS_Desc.GetBOSDescriptor = get_bos;
    USBD_CUSTOM_HID.GetFSConfigDescriptor = get_config;
    USBD_CUSTOM_HID.Init = init;
    USBD_CUSTOM_HID.DeInit = deinit;
    USBD_CUSTOM_HID.Setup = setup;
    USBD_CUSTOM_HID.DataOut = data_out;
}

void CastUsb_Stop(uint8_t reason) {
    IrqState lock = Irq_Save();
    if (session)
        reset(0, reason);
    Irq_Restore(lock);
}

uint32_t CastUsb_Poll(uint32_t now, uint16_t *id) {
    IrqState lock = Irq_Save();
    if (session && (int32_t)(now - activity) > CAST_TIMEOUT)
        reset(0, CAST_TIMEOUT_ERROR);
    *id = session;
    uint32_t gen = generation;
    Irq_Restore(lock);
    return gen;
}

unsigned CastUsb_Take(uint32_t gen, uint8_t *dest) {
    IrqState lock = Irq_Save();
    unsigned n = 0;
    if (gen == generation && tail != head) {
        n = sizes[tail];
        // 满包走固定长度拷贝，缩短保护区；短包绝不读取旧数据。
        if (n == CAST_PACKET)
            memcpy(dest, packets[tail], CAST_PACKET);
        else
            memcpy(dest, packets[tail], n);
        tail = (tail + 1) % SLOTS;
        arm();
    }
    Irq_Restore(lock);
    return n;
}

void CastUsb_Ack(uint32_t gen, uint32_t frame) {
    IrqState lock = Irq_Save();
    if (gen == generation && session)
        acknowledged = frame;
    Irq_Restore(lock);
}

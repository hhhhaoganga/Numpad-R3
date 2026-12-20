#include "keyboard.h"
#include "irq_guard.h"
#include "keymap.h"
#ifndef HOST_TEST
#include "main.h"
#endif
#include <string.h>

/* Index is the physical RGB chain index. Pair matrix bit with USB usage.
 * R3: '+' is electrically ROW3/COL4; Enter is ROW5/COL4, not ROW4.
 * SW5/6/7 use D6/7/5 respectively, not the same-numbered diodes. */
typedef struct {
    uint8_t bit, usage;
} Binding;

static const Binding bindings[KEY_COUNT] = R3_KEY_BINDINGS;

enum { DEPTH = 32 };

static const struct {
    uint16_t period, press, release;
} profiles[KEYS_MODES] = {{1000, 5000, 5000}, {250, 1000, 5000}, {250, 0, 5000}};

static unsigned profile = KEYS_BALANCED;
static uint32_t overflows;
static uint8_t media;

uint8_t Keys_Media(void) {
    return media;
}

static struct {
    uint32_t recent, stable, delivered, blocked, fifo[DEPTH];
    bool local, release;
    uint8_t head, count, recent_peak;
    uint32_t raw, edge[KEY_COUNT], onset[KEY_COUNT], candidate;
    PressTiming timing[DEPTH];
} k;

bool Keys_Idle(void) {
    IrqState primask = Irq_Save();
    bool idle = !(k.stable | k.raw | k.count | k.delivered);
    Irq_Restore(primask);
    return idle;
}

uint8_t Keys_Physical(uint32_t *held, uint32_t *pressed, bool capture) {
    IrqState primask = Irq_Save();
    uint8_t peak = capture ? k.recent_peak : 0;
    *held = k.stable;
    *pressed = capture ? k.recent : 0;
    k.recent = 0;
    k.recent_peak = 0;
    Irq_Restore(primask);
    return peak;
}

unsigned Keys_Mode(void) {
    return profile;
}

unsigned Keys_Period(void) {
    return profiles[profile].period;
}

uint32_t Keys_Overflows(void) {
    return overflows;
}

bool Keys_Profile(unsigned mode) {
    if (mode >= KEYS_MODES || k.stable || k.raw || k.count || k.delivered)
        return false;
    profile = mode;
    k.candidate = 0;
    return true;
}

void Keys_Reset(void) {
    memset(&k, 0, sizeof k);
    /* Release any pre-suspend keys before resampling held switches. */
    k.count = 1;
    k.release = true;
}

/* Main loop switches modes with the scan interrupt masked. Flush any queued taps,
 * send an all-up once, and suppress already-held keys until released. */
void Keys_Route(bool local) {
    if (k.local == local)
        return;
    k.local = local;
    k.blocked = k.stable;
    k.delivered = 0;
    k.head = 0;
    k.count = 1;
    k.fifo[0] = 0;
    k.release = true;
    k.timing[0].count = 0;
}

bool Keys_LocalOnly(void) {
    return k.count && k.local && !k.release && !((k.fifo[k.head] ^ k.delivered) & 1u);
}

/* Monotonic microseconds, not a scan count. Short interruptions do not
 * accelerate debounce. Retain T0 across contact bounce until 5 ms quiet. */
void Keys_SampleAt(uint32_t matrix, uint32_t now) {
    uint32_t old = k.stable;
    for (unsigned i = 0; i < KEY_COUNT; i++) {
        uint32_t f = 1u << i;
        bool down = (matrix & (1u << bindings[i].bit)) != 0;
        if (down != !!(k.raw & f)) {
            if (down && !(old & f)) {
                if (!(k.candidate & f) || now - k.edge[i] >= 5000u)
                    k.onset[i] = now;
                k.candidate |= f;
            }
            k.raw ^= f;
            k.edge[i] = now;
        }
        if (down == !!(old & f))
            continue;
        unsigned required = down ? profiles[profile].press : profiles[profile].release;
        if (now - k.edge[i] >= required) {
            k.stable ^= f;
            k.candidate &= ~f;
        }
    }
    k.blocked &= k.stable;
    if (old == k.stable)
        return;
    if (k.stable & ~old) {
        k.recent |= k.stable & ~old;
        unsigned count = __builtin_popcount(k.stable);
        if (count > k.recent_peak)
            k.recent_peak = (uint8_t)count;
    }
    /* On prolonged host backpressure always converge to the latest state.
       The discontinuity is counted, never presented as a latency sample. */
    bool full = k.count == DEPTH;
    if (full) {
        k.count = 0;
        overflows++;
    }
    unsigned pos = (k.head + k.count) % DEPTH;
    uint32_t visible = k.stable & ~k.blocked;
    k.fifo[pos] = visible;
    k.count++;
    PressTiming *event = &k.timing[pos];
    event->count = 0;
    event->accepted = now;
    if (k.local || full)
        return;
    for (uint32_t bits = visible & ~old; bits; bits &= bits - 1)
        event->first[event->count++] = k.onset[__builtin_ctz(bits)];
}

void Keys_Timing(PressTiming *timing) {
    if (!k.count)
        timing->count = 0;
    else
        *timing = k.timing[k.head];
}
#ifdef HOST_TEST
void Keys_Sample(uint32_t matrix) {
    static uint32_t now;
    Keys_SampleAt(matrix, now += Keys_Period());
}
#endif
bool Keys_Peek(uint8_t report[KEY_REPORT_LEN]) {
    if (!k.count)
        return false;
    memset(report, 0, KEY_REPORT_LEN);
    report[0] = R3_USB_KEYBOARD_REPORT;
    media = 0;
    /* Calculator retains physical digits/operators and the original Num Lock.
       For normal typing a usage remains held while ANY mapped source is down. */
    uint32_t visible = k.fifo[k.head] & (k.local ? 1u : ~0u);
    while (visible) {
        unsigned index = __builtin_ctz(visible);
        unsigned u = k.local ? bindings[index].usage : Map_Code(index);
        if (u >= R3_MEDIA_BASE && u < R3_MEDIA_BASE + 8)
            media |= (uint8_t)(1u << (u - R3_MEDIA_BASE));
        else if (u >= 0xe0 && u <= 0xe7)
            report[1] |= (uint8_t)(1u << (u - 0xe0));
        else if (u >= 4 && u <= 0xdd) {
            unsigned bit = u - 4;
            report[3 + (bit >> 3)] |= (uint8_t)(1u << (bit & 7u));
        }
        visible &= visible - 1;
    }
    return true;
}

uint8_t Keys_StudioVersion(const uint8_t request[32]) {
    /* 只有显式请求新能力才返回新版本；老客户端收到的版本号不变。 */
    const uint8_t *probe = request + 6;
    if (memcmp(probe, R3_TAG_PANEL, 7))
        return R3_CAP_STUDIO;
    if (memcmp(probe, R3_TAG_PANEL, 10))
        return R3_CAP_PERFORMANCE;
    if (memcmp(probe, R3_TAG_PANEL, 14))
        return R3_CAP_NKRO;
    if (memcmp(probe, R3_TAG_PANEL, 18))
        return R3_CAP_PET;
    return memcmp(probe, R3_TAG_PANEL, sizeof(R3_TAG_PANEL) - 1) ? R3_CAP_MAP : R3_CAP_MODULES;
}

uint32_t Keys_Consume(void) {
    if (!k.count)
        return 0;
    uint32_t next = k.fifo[k.head], pressed = next & ~k.delivered;
    k.release = false;
    k.delivered = next;
    k.head = (k.head + 1) % DEPTH;
    --k.count;
    return pressed;
}

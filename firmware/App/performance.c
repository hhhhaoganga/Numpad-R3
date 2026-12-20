#include "performance.h"
#include <string.h>
#include "irq_guard.h"

/* Inter-scan timing over a completed one-second window. Keep interrupt work
 * bounded. TIM2 runs while the foreground sleeps in WFI. */
static struct {
    bool began;
    uint32_t previous, begin, periods, jitter, cost, missed, overflow_base;
    uint32_t hz, max_jitter, max_cost;
} scan;

void Perf_ResetScan(void) {
    memset(&scan, 0, sizeof scan);
    scan.overflow_base = Keys_Overflows();
}

void Perf_Scan(uint32_t start, uint32_t finish, unsigned skipped) {
    if (!scan.began) {
        scan.began = true;
        scan.begin = start;
    } else {
        uint32_t dt = start - scan.previous, period = Keys_Period();
        uint32_t diff = dt > period ? dt - period : period - dt;
        if (diff > scan.jitter)
            scan.jitter = diff;
        scan.periods++;
    }
    scan.previous = start;
    scan.missed += skipped;
    if (finish - start > scan.cost)
        scan.cost = finish - start;
    uint32_t elapsed = start - scan.begin;
    if (elapsed >= 1000000u) {
        scan.hz = (uint32_t)(((uint64_t)scan.periods * 1000000u + elapsed / 2) / elapsed);
        scan.max_jitter = scan.jitter;
        scan.max_cost = scan.cost;
        scan.begin = start;
        scan.periods = scan.jitter = scan.cost = 0;
    }
}

enum { N = 256, PARTS = 5 };

typedef struct {
    uint32_t debounce, queue, usb;
} SampleTime;

typedef struct {
    SampleTime t[N];
    unsigned n, pos;
} Window;

static Window windows[KEYS_MODES];
static PressTiming flight;
static uint32_t sent;

void Perf_Arm(uint32_t submit) {
    Keys_Timing(&flight);
    sent = submit;
}

void Perf_Abort(void) {
    flight.count = 0;
}

/* Called only at completion of keyboard EP1 IN, never for vendor traffic. */
void Perf_Complete(uint32_t now) {
    Window *w = &windows[Keys_Mode()];
    for (unsigned i = 0; i < flight.count; i++) {
        w->t[w->pos] = (SampleTime){flight.accepted - flight.first[i], sent - flight.accepted, now - sent};
        w->pos = (w->pos + 1) % N;
        if (w->n < N)
            w->n++;
    }
    Perf_Abort();
}

/* Main loop with interrupts masked; no changes during a held key, a queued
 * release, or an outstanding press. Action 3 clears only the active mode. */
bool Perf_Command(unsigned action) {
    if (flight.count || action > KEYS_MODES)
        return false;
    if (!Keys_Profile(action == KEYS_MODES ? Keys_Mode() : action))
        return false;
    if (action == KEYS_MODES) {
        Window *w = &windows[Keys_Mode()];
        w->n = w->pos = 0;
    }
    Perf_ResetScan();
    return true;
}

static uint8_t data[23 * PARTS], generation;
static uint32_t sorted[N];

static void u16(unsigned offset, uint32_t n) {
    uint16_t a = n > 65535 ? 65535 : (uint16_t)n;
    memcpy(data + offset, &a, 2);
}

static void u32(unsigned offset, uint32_t n) {
    memcpy(data + offset, &n, 4);
}

static uint32_t mean(uint64_t x, unsigned n) {
    return (uint32_t)((x + n / 2) / n);
}

static void summarize(unsigned mode) {
    Window *w = &windows[mode];
    unsigned n = w->n;
    if (!n)
        return;
    unsigned bins[12] = {0};
    uint64_t d = 0, q = 0, u = 0;
    for (unsigned i = 0; i < n; i++) {
        SampleTime s = w->t[i];
        d += s.debounce;
        q += s.queue;
        u += s.usb;
        uint32_t total = s.debounce + s.queue + s.usb;
        unsigned j = i;
        while (j && sorted[j - 1] > total) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = total;
        bins[total >= 11000 ? 11 : total / 1000]++;
    }
    unsigned pos = 65 + 10 * mode;
    uint32_t avg = mean(d + q + u, n), p95 = sorted[(n * 95 + 99) / 100 - 1];
    u16(pos, n);
    u32(pos + 2, avg);
    u32(pos + 6, p95);
    if (mode == Keys_Mode()) {
        u16(15, n);
        u32(17, avg);
        u32(21, p95);
        u32(25, sorted[n - 1]);
        u32(29, mean(d, n));
        u32(33, mean(q, n));
        u32(37, mean(u, n));
        for (unsigned i = 0; i < 12; i++)
            u16(41 + 2 * i, bins[i]);
    }
}

/* Only called in handle_command when EP1 is idle: no keyboard completion
 * can modify the history until the foreground submits its next key report. */
bool Perf_Read(unsigned index, unsigned id, uint8_t *tx) {
    if (!index) {
        memset(data, 0, sizeof data);
        ++generation;
        data[0] = (uint8_t)Keys_Mode();
        IrqState mask = Irq_Save();
        u16(1, scan.hz);
        u16(3, scan.max_jitter);
        u16(5, scan.max_cost);
        u32(7, scan.missed);
        u32(11, Keys_Overflows() - scan.overflow_base);
        Irq_Restore(mask);
        for (unsigned i = 0; i < KEYS_MODES; i++)
            summarize(i);
    } else if (index >= PARTS || id != generation)
        return false;
    tx[7] = generation;
    tx[8] = PARTS;
    memcpy(tx + 9, data + 23 * index, 23);
    return true;
}

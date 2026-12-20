#include <assert.h>
#include <stdio.h>
#include "irq_guard.h"
#include "scan_schedule.h"

int main(void) {
    for (unsigned initial = 0; initial <= 1; ++initial) {
        simulated_primask = initial;
        IrqState outer = Irq_Save();
        IrqState nested = Irq_Save();
        assert(outer == initial && nested == 1 && simulated_primask == 1);
        Irq_Restore(nested);
        assert(simulated_primask == 1);
        Irq_Restore(outer);
        assert(simulated_primask == initial);
    }
    const uint32_t anchors[] = {0, UINT32_MAX, UINT32_MAX - 1000u, 0x7ffffff0u};
    for (unsigned a = 0; a < 4; a++)
        for (unsigned period = 250; period <= 1000; period *= 4) {
            for (unsigned dt = 0; dt < 100000; dt++) {
                ScanDeadline d = Scan_Next(anchors[a], anchors[a] + dt, period);
                uint32_t wait = d.compare_us - (anchors[a] + dt);
                assert(wait > 4 && wait <= period + 4);
                assert(d.missed == (dt + 4) / period);
                assert(d.compare_us == anchors[a] + period * (1 + d.missed));
            }
        }
    puts("PASS: nested interrupt masks; 800000 deadlines including TIM2 wrap, guard and stalls");
}

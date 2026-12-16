/* One-shot runtime guard, independent of HAL. */
#ifndef CC_STOCK5510_ID_GATE_H
#define CC_STOCK5510_ID_GATE_H
#include <stdint.h>
typedef struct { uint32_t mark; unsigned stage; } Gate;
static inline int gate_step(Gate *g, uint32_t ms, unsigned mask)
{
    /* Debounced release -> KEY0 alone 1200 ms -> release for 50 ms.
       Any combo, premature release or other key restarts from idle. */
    switch (g->stage) {
    case 0: if (!mask) {g->mark = ms; g->stage = 1;} break;
    case 1: if (mask) g->stage = 0; else if (ms - g->mark >= 100) g->stage = 2; break;
    case 2: if (mask == 1) {g->stage = 3; g->mark = ms;} else if (mask) g->stage = 0; break;
    case 3: if (mask != 1) g->stage = 0; else if (ms - g->mark >= 1200) g->stage = 4; break;
    case 4: if (!mask) {g->stage = 5; g->mark = ms;} else if (mask != 1) g->stage = 0; break;
    case 5: if (mask) g->stage = 0; else if (ms - g->mark >= 50) {g->stage = 0; return 1;} break;
    default: g->stage = 0;
    }
    return 0;
}

static inline int panel_ok(unsigned id, unsigned w, unsigned h)
{
    return id == 0x5510 && w == 800 && h == 480;
}
#endif

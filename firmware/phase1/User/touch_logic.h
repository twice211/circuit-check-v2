/* Clean-room interpretation of the Explorer V3.4 / MD0430 capacitive profile.
 * No board IO here. All elapsed times use uint32_t wrapping milliseconds. */
#ifndef CC_TOUCH_LOGIC_H
#define CC_TOUCH_LOGIC_H
#include <stdint.h>
#include <string.h>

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
    return (id == 0x5510 || id == 0x9806) && w == 800 && h == 480;
}

static inline int product_ok(const uint8_t id[4])
{
    return !memcmp(id, "911", 4) || !memcmp(id, "9147", 4) ||
           !memcmp(id, "1158", 4) || !memcmp(id, "9271", 4);
}

enum { T_NONE, T_DOWN, T_MOVE, T_HOLD, T_TAP, T_UP, T_CANCEL, T_LOST };
typedef struct {
    uint32_t since, last;
    uint16_t x, y;
    uint8_t down, held, blocked, target, seen;
} Finger;
static const uint16_t target_xy[5][2] = {{62,58},{737,58},{62,421},{737,421},{400,240}};
static inline uint8_t target_at(unsigned x, unsigned y)
{
    for (unsigned i = 0; i < 5; ++i)
        if (x + 46U >= target_xy[i][0] && x <= target_xy[i][0] + 46U &&
            y + 36U >= target_xy[i][1] && y <= target_xy[i][1] + 36U)
            return i + 1;
    return 0;
}
static inline unsigned finger_sample(Finger *f, uint32_t ms, int fresh, unsigned n,
                                     unsigned raw_x, unsigned raw_y)
{
    if (f->down && ms - f->last > 250) {
        f->down = f->target = 0;
        f->blocked = !fresh || n != 0;
        return T_LOST;
    }
    if (!fresh) return T_NONE;
    f->last = ms;
    if (!n) {
        f->blocked = 0;
        if (!f->down) return T_NONE;
        f->down = 0;
        if (f->held || ms - f->since >= 700 || !f->target || ms - f->since < 20)
            return T_UP;
        f->seen |= (uint8_t)(1U << (f->target - 1));
        return T_TAP;
    }
    if (f->blocked) return T_NONE;
    if (n != 1 || raw_x >= 480 || raw_y >= 800) {
        f->blocked = 1;
        f->down = f->target = 0;
        return T_CANCEL;
    }
    /* Fixed portrait 480x800 sensor -> zero-based 800x480 landscape. */
    unsigned x = 799 - raw_y, y = raw_x;
    unsigned changed = f->x != x || f->y != y;
    f->x = (uint16_t)x; f->y = (uint16_t)y;
    if (!f->down) {
        f->since = ms; f->down = 1; f->held = 0; f->target = target_at(x, y);
        return T_DOWN;
    }
    if (f->target != target_at(x, y)) f->target = 0;
    if (!f->held && ms - f->since >= 700) {f->held = 1; return T_HOLD;}
    return changed ? T_MOVE : T_NONE;
}
#endif

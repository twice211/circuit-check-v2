#ifndef CC_LOCAL_TAP_H
#define CC_LOCAL_TAP_H

#include <stdint.h>

enum { TP_WIDTH=800, TP_HEIGHT=480, TP_LCD_ID=0x5510 };
enum { TP_OPEN=1, TP_TILE0=2, TP_BACK=10 };
enum { TAP_QUIET=0, TAP_ARMED, TAP_PRESSED, TAP_BLOCKED };
typedef struct {
    uint32_t since;
    uint16_t x, y;
    uint8_t stage, target;
} LocalTap;

static inline int local_touch_xy(unsigned rx, unsigned ry, unsigned *x, unsigned *y)
{
    if (rx >= TP_HEIGHT || ry > TP_WIDTH)
        return 0;
    *x = ry ? TP_WIDTH - ry : TP_WIDTH - 1U;
    *y = rx;
    return 1;
}

static inline unsigned tap_diff(unsigned a, unsigned b)
{
    return a > b ? a - b : b - a;
}

/* A key invalidates any unfinished gesture and suppresses nearby taps. If a
 * down report is already known, require a confirmed all-up before rearming. */
static inline void local_tap_cancel(LocalTap *tap, uint32_t now, unsigned down)
{
    tap->stage = down || tap->stage >= TAP_PRESSED ? TAP_BLOCKED : TAP_QUIET;
    tap->since = now;
}

/* BUSY/no ready never means "finger lifted". First allow a quiet period or
 * an explicit up; every accepted tap then requires a fresh up report. */
static inline unsigned local_tap_step(LocalTap *tap, uint32_t now, unsigned fresh,
                                      unsigned count, unsigned target, unsigned x, unsigned y)
{
    const uint32_t span = now - tap->since;
    if (!fresh) {
        if (tap->stage == TAP_QUIET && span >= 120U)
            tap->stage = TAP_ARMED;
        else if (tap->stage == TAP_PRESSED && span > 750U)
            tap->stage = TAP_BLOCKED;
        return 0;
    }
    if (!count) {
        const unsigned action = tap->stage == TAP_PRESSED && span >= 24U && span <= 750U
                              ? tap->target : 0U;
        tap->stage = TAP_ARMED;
        return action;
    }
    if (tap->stage == TAP_BLOCKED)
        return 0;
    if (tap->stage == TAP_QUIET || count != 1U || !target) {
        tap->stage = TAP_BLOCKED;
    } else if (tap->stage == TAP_ARMED) {
        tap->stage = TAP_PRESSED;
        tap->since = now;
        tap->target = (uint8_t)target;
        tap->x = (uint16_t)x;
        tap->y = (uint16_t)y;
    } else if (target != tap->target || tap_diff(x,tap->x) > 40U ||
               tap_diff(y,tap->y) > 40U || span > 750U) {
        tap->stage = TAP_BLOCKED;
    }
    return 0;
}

#endif

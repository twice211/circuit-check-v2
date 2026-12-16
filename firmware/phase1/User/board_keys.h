#ifndef CIRCUIT_CHECK_BOARD_KEYS_H
#define CIRCUIT_CHECK_BOARD_KEYS_H

#include <stdint.h>

/* Pressed bits are active-high here, not raw GPIO levels. */
enum { BK_NONE = 0, BK_NEXT = 1, BK_INFO = 2, BK_HOME = 4 };
enum { BK_DEBOUNCE_MS = 25, BK_MAX_GAP_MS = 10 };

typedef struct {
    uint32_t since_ms, last_ms;
    uint8_t candidate, armed;
} BoardKeys;

static inline BoardKeys board_keys_begin(uint32_t now)
{
    /* Never accept a held-at-boot key until all keys have been released. */
    BoardKeys keys = {now, now, BK_NONE, 0};
    return keys;
}

/* Call once per tick during normal polling. No wait, auto-repeat or chord
 * priority. A long scheduling gap or chord requires a new stable release. */
static inline uint8_t board_keys_poll(BoardKeys *keys, uint32_t now, uint8_t down)
{
    if (now - keys->last_ms > BK_MAX_GAP_MS ||
        (down && down != BK_NEXT && down != BK_INFO && down != BK_HOME)) {
        keys->armed = 0;
        keys->since_ms = now;
    }
    keys->last_ms = now;
    if (down != keys->candidate) {
        keys->candidate = down;
        keys->since_ms = now;
    }
    if (now - keys->since_ms < BK_DEBOUNCE_MS)
        return BK_NONE;
    if (!down) {
        keys->armed = 1;
        return BK_NONE;
    }
    if (!keys->armed)
        return BK_NONE;
    keys->armed = 0;
    return down;
}

#endif

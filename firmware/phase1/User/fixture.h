#ifndef CIRCUIT_CHECK_FIXTURE_H
#define CIRCUIT_CHECK_FIXTURE_H

#include <stdint.h>

/* Only for the 3.3 V, 3 x 10 kOhm X/A divider with both 470 kOhm
 * pull-downs. A low red reading is not proof of an open DUT: a missing
 * lead, bad contact or a path to ground can look the same. */
typedef enum
{
    FIXTURE_RETEST = 0,
    FIXTURE_NORMAL,
    FIXTURE_SUSPECT_OPEN
} FixtureState;

typedef struct
{
    FixtureState candidate;
    uint8_t consecutive;
} FixtureFilter;

/* Start with a zeroed filter. Feed one pair of frame means, not individual
 * ADC conversions. Any failed acquisition invalidates the whole pair. */
static inline FixtureState fixture_update(FixtureFilter *filter, int valid,
                                          uint16_t pa5_mv, uint16_t pa4_mv)
{
    FixtureState candidate = FIXTURE_RETEST;
    if (valid && pa4_mv >= 900U && pa4_mv <= 1300U)
    {
        if (pa5_mv >= 1900U && pa5_mv <= 2450U)
            candidate = FIXTURE_NORMAL;
        else if (pa5_mv <= 50U)
            candidate = FIXTURE_SUSPECT_OPEN;
    }

    /* Never hold the previous label across a rejection or a transition. */
    if (candidate != filter->candidate || candidate == FIXTURE_RETEST)
    {
        filter->candidate = candidate;
        filter->consecutive = 0;
    }
    if (candidate != FIXTURE_RETEST && filter->consecutive < 3U)
        ++filter->consecutive;
    return filter->consecutive == 3U ? candidate : FIXTURE_RETEST;
}

static inline const char *fixture_name(FixtureState state)
{
    switch (state)
    {
        case FIXTURE_NORMAL:       return "NORMAL";
        case FIXTURE_SUSPECT_OPEN: return "SUSPECT_OPEN";
        default:                   return "RETEST";
    }
}

#endif

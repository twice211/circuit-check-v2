#ifndef CIRCUIT_CHECK_RESISTANCE_H
#define CIRCUIT_CHECK_RESISTANCE_H

#include <stdint.h>

/* Passive fixed-range fixture only. 3V3--10k--S--10k--GND; S--Rref--X--Rx--GND.
 * PA4 senses S and PA5 senses X through separate 1k resistors. No pull-downs.
 * This estimates an isolated, discharged resistor. It cannot detect an active DUT. */
#ifndef PROBE_RREF_OHM
#define PROBE_RREF_OHM 10000U
#endif
#if PROBE_RREF_OHM < 9900U || PROBE_RREF_OHM > 10100U
#error This fixture requires a measured 10k reference within 1 percent
#endif

typedef enum
{
    OHM_INVALID = 0, OHM_UNSTABLE, OHM_WAIT,
    OHM_LOW, OHM_GREY, OHM_IN_RANGE, OHM_OVER, OHM_OPEN
} OhmState;

typedef struct
{
    OhmState state;
    uint32_t ohm; /* meaningful ONLY for OHM_IN_RANGE */
} OhmResult;

typedef struct
{
    OhmState candidate;
    uint16_t anchor_s, anchor_x;
    uint8_t consecutive;
} OhmFilter;

static inline const char *ohm_name(OhmState state)
{
    switch (state)
    {
        case OHM_UNSTABLE: return "UNSTABLE";
        case OHM_WAIT:     return "WAIT";
        case OHM_LOW:      return "CONT?";
        case OHM_GREY:     return "GREY";
        case OHM_IN_RANGE: return "NO_CONT?";
        case OHM_OVER:     return "OVER";
        case OHM_OPEN:     return "OPEN?";
        default:           return "INVALID";
    }
}

static inline OhmResult ohm_estimate(uint16_t s, uint16_t x)
{
    /* With the three equal nominal resistors and VREF+ near board 3V3,
     * Kirchhoff gives 3*S-X = 4096 codes. Guard the wiring before division.
     * This check is NOT a protection circuit or proof of correct wiring. */
    const int32_t inferred = 3 * (int32_t)s - (int32_t)x;
    if (s < 1250U || s > 2200U || x > s + 8U || inferred < 3890 || inferred > 4300)
        return (OhmResult){OHM_INVALID, 0};
    if (x + 8U >= s) /* zero, slightly inverted or very small denominator */
        return (OhmResult){OHM_OPEN, 0};

    const uint32_t d = (uint32_t)s - x;
    const uint32_t n = (uint32_t)PROBE_RREF_OHM * x;
    /* Provisional coarse screening ONLY. Do not display precise low-ohm
     * values or infer a true break from the open/high-resistance region. */
    if (n <= 150U * d)     return (OhmResult){OHM_LOW, 0};
    if (n < 500U * d)      return (OhmResult){OHM_GREY, 0};
    if (n > 100000U * d)   return (OhmResult){OHM_OVER, 0};
    return (OhmResult){OHM_IN_RANGE, (n + d / 2U) / d};
}

static inline OhmResult ohm_update(OhmFilter *f, int valid, uint16_t s, uint16_t x,
                                   uint16_t s_span, uint16_t x_span)
{
    OhmResult reading = valid ? ohm_estimate(s, x) : (OhmResult){OHM_INVALID, 0};
    if (reading.state != OHM_INVALID && (s_span > 16U || x_span > 16U))
        reading = (OhmResult){OHM_UNSTABLE, 0};
    if (reading.state == OHM_INVALID || reading.state == OHM_UNSTABLE)
    {
        *f = (OhmFilter){0};
        return reading;
    }
    /* A changed resistor can land in the SAME class. Reconfirm the pair,
     * not only the label. Invalidate any old estimate on the first change. */
    if (reading.state != f->candidate ||
        s > f->anchor_s + 16U || f->anchor_s > s + 16U ||
        x > f->anchor_x + 16U || f->anchor_x > x + 16U)
    {
        f->candidate = reading.state;
        f->anchor_s = s;
        f->anchor_x = x;
        f->consecutive = 0;
    }
    if (f->consecutive < 3U)
        ++f->consecutive;
    return f->consecutive == 3U ? reading : (OhmResult){OHM_WAIT, 0};
}

#ifdef PROBE_OHM_R1
/* Never overwrite the acquired ADC trace. Per channel, a single moderate
 * outlier may be ignored only if exactly one end can be removed to restore
 * the original span limit. Repeated, ambiguous and large excursions fail. */
typedef struct { uint16_t raw, center, span; } OhmBurst;
static inline OhmBurst ohm_r1_burst(const uint16_t *codes, unsigned n)
{
    uint32_t sum = 0;
    uint16_t lo = UINT16_MAX, lo2 = UINT16_MAX, hi = 0, hi2 = 0;
    for (unsigned i = 0; i < n; ++i) {
        uint16_t v = codes[i];
        sum += v;
        if (v <= lo) { lo2 = lo; lo = v; } else if (v < lo2) lo2 = v;
        if (v >= hi) { hi2 = hi; hi = v; } else if (v > hi2) hi2 = v;
    }
    uint16_t mean = sum / n;
    OhmBurst burst = {mean, mean, hi-lo};
    if (burst.span > 16 && burst.span <= 64) {
        int drop_lo = hi-lo2 <= 16, drop_hi = hi2-lo <= 16;
        if (drop_lo != drop_hi) {
            burst.center = (sum - (drop_lo ? lo : hi)) / (n-1);
            burst.span = drop_lo ? hi-lo2 : hi2-lo;
        }
    }
    return burst;
}

static inline OhmResult ohm_r1_update(OhmFilter *f, const uint16_t *s, const uint16_t *x, unsigned n)
{
    if (n != 10 && n != 32)
        return ohm_update(f, 0, 0, 0, 0, 0);
    OhmBurst a = ohm_r1_burst(s, n), b = ohm_r1_burst(x, n);
    OhmState raw = ohm_estimate(a.raw,b.raw).state;
    OhmState robust = ohm_estimate(a.center,b.center).state;
    if (raw == OHM_INVALID || robust == OHM_INVALID)
        return ohm_update(f, 0, 0, 0, 0, 0);
    /* Don't promote threshold-crossing data into a different fixture class. */
    return ohm_update(f, 1, a.center, b.center, raw == robust ? a.span : 17U, b.span);
}
#endif
#endif

#include "ina226.h"
#include <stdio.h>

const char *ina_name(InaStatus s)
{
    static const char *const names[] = {
        "RAW_ONLY", "OHM_EST", "LOCKED", "LINE_LOW", "I2C_INIT", "NACK",
        "BUSY", "TIMEOUT", "IO_ERROR", "BAD_ID", "BAD_CONFIG", "OVERFLOW",
        "NOT_READY", "CHANGED", "BUS_RANGE", "SHUNT_RANGE", "BAD_PARAM",
        "ID_OK", "R100_EST"
    };
    return (unsigned)s < sizeof(names) / sizeof(names[0]) ? names[s] : "INVALID";
}

static int32_t rounded(int64_t num, int64_t den)
{
    return (int32_t)((num + (num < 0 ? -(den / 2) : den / 2)) / den);
}

static InaStatus convert(const InaConfig *cfg, InaFrame *out)
{
    /* TI SBOS547C, sections 7.1.2 and 7.1.3. This build is for a current-
     * limited 3.3 V demo, not the full common-mode range of the IC. */
    if (out->bus > 2880U) return INA_BUS_RANGE; /* includes reserved bit 15 */
    if (out->shunt == 0x8000U || out->shunt == 0x7fffU) return INA_SHUNT_RANGE;
    int32_t code = out->shunt;
    if (code >= 32768) code -= 65536;
    out->bus_uv = (int32_t)out->bus * 1250;
    out->shunt_nv = code * 2500;
    if (out->bus_uv > 3450000) out->alarm |= INA_BUS_HIGH;
    if (code >= 28000 || code <= -28000) out->alarm |= INA_SHUNT_HIGH;
    if (!cfg->shunt_uohm) return INA_RAW;
    /* |numerator| < 3e14, R >= 1000 uohm, V <= 3.6 V:
     * |I| < 81920000 uA, |P| < 294912000 uW. No intermediate rounding. */
    const int64_t v = out->shunt_nv;
    out->current_ua = rounded(v * 1000, cfg->shunt_uohm);
    out->power_uw = rounded(v * out->bus_uv, (int64_t)cfg->shunt_uohm * 1000);
    if (cfg->limit_ma && (v < 0 ? -v : v) >= (int64_t)cfg->limit_ma * cfg->shunt_uohm)
        out->alarm |= INA_CURRENT_HIGH;
    return cfg->nominal_r100 ? INA_R100 : INA_EST;
}

InaStatus ina_sample(const InaConfig *cfg, InaRead read_word, InaFrame *out)
{
    *out = (InaFrame){0};
    if (cfg->address < 0x40 || cfg->address > 0x4f ||
        (cfg->id_only && cfg->shunt_uohm) ||
        (cfg->nominal_r100 && cfg->shunt_uohm != 100000) ||
        (cfg->shunt_uohm && (cfg->shunt_uohm < 1000 || cfg->shunt_uohm > 1000000)) ||
        (!cfg->shunt_uohm && (cfg->limit_ma || cfg->polarity_checked)) ||
        cfg->limit_ma > 100 || (int64_t)cfg->limit_ma * cfg->shunt_uohm > 70000000)
        return INA_PARAM;

    /* Every frame rechecks identity. Only the two TI-documented die values
     * are accepted. Do not read the destructive status register of a device
     * with the wrong identity, non-reset config or nonzero calibration. */
    static const uint8_t regs[] = {0xfe, 0xff, 0x00, 0x05, 0x06};
    uint16_t *const dest[] = {&out->manufacturer, &out->die, &out->config,
                             &out->cal, &out->flags};
    for (unsigned i = 0; i < sizeof(regs); ++i) {
        InaStatus s = read_word(cfg->address, regs[i], dest[i]);
        if (s != INA_RAW) return s;
        ++out->have;
        if (i == 0 && out->manufacturer != 0x5449) return INA_ID;
        if (i == 1 && out->die != 0x2260 && out->die != 0x2261) return INA_ID;
        if (i == 2 && out->config != 0x4127) return INA_CONFIG;
        if (i == 3 && out->cal != 0) return INA_CONFIG;
        if (i == 3 && cfg->id_only) return INA_ID_ONLY;
    }
    /* Reading 06h clears CVRF. Recheck after both operands; if the device
     * finished another conversion during the read, never publish a mixed
     * pair. At 84 kHz three reads take at least ~1.61 ms vs nominal 2.2 ms
     * for one conversion pair. Two attempts are not enough at all phases.
     * Bound the retry cost; a failed transfer always stops immediately. */
    for (unsigned attempt = 0; attempt < 12; ++attempt) {
        if (out->flags & 4U) return INA_OVERFLOW;
        if (out->flags & ~0x000cU) return INA_CONFIG;
        if (!(out->flags & 8U)) return INA_NOT_READY;
        uint16_t shunt, bus, after;
        InaStatus s = read_word(cfg->address, 0x01, &shunt);
        if (s == INA_RAW) s = read_word(cfg->address, 0x02, &bus);
        if (s == INA_RAW) s = read_word(cfg->address, 0x06, &after);
        if (s != INA_RAW) return s;
        if (after & 4U) { out->flags = after; return INA_OVERFLOW; }
        if (after & ~0x000cU) { out->flags = after; return INA_CONFIG; }
        if (after & 8U) continue;
        out->shunt = shunt;
        out->bus = bus;
        out->have = 7;
        return convert(cfg, out);
    }
    return INA_CHANGED;
}

const char *ina_direction(const InaConfig *cfg, InaStatus status, const InaFrame *f)
{
    if (!ina_estimate(status) || !cfg->polarity_checked) return "";
    /* Suppress direction within +/-25 uV. Not a system accuracy bound. */
    if (f->shunt_nv > 25000) return "IN+_TO_IN-";
    if (f->shunt_nv < -25000) return "IN-_TO_IN+";
    return "UNCERTAIN";
}

void ina_csv_header(void)
{
    printf("seq,tick_ms,addr7,status,manufacturer,die,config,cal,flags,"
           "shunt_raw,bus_raw,bus_mv,shunt_uv,r_uohm,est_ua,est_uw,"
           "limit_ma,alarm_bits,direction\r\n");
}

void ina_csv_row(uint32_t seq, uint32_t tick, const InaConfig *cfg,
                 InaStatus status, const InaFrame *f)
{
    const uint16_t fields[] = {f->manufacturer, f->die, f->config, f->cal,
                               f->flags, f->shunt, f->bus};
    const int valid = ina_valid(status);
    printf("%lu,%lu,0x%02X,%s", (unsigned long)seq, (unsigned long)tick,
           (unsigned)cfg->address, ina_name(status));
    for (unsigned i = 0; i < 7; ++i) {
        putchar(',');
        if (i < f->have) printf("0x%04X", (unsigned)fields[i]);
    }
    if (valid) {
        const long n = f->shunt_nv < 0 ? -f->shunt_nv : f->shunt_nv;
        printf(",%ld.%02ld,%s%ld.%ld", (long)f->bus_uv / 1000,
               (long)f->bus_uv % 1000 / 10, f->shunt_nv < 0 ? "-" : "",
               n / 1000, n % 1000 / 100);
    } else printf(",,");
    putchar(',');
    if (cfg->shunt_uohm) printf("%lu", (unsigned long)cfg->shunt_uohm);
    if (ina_estimate(status))
        printf(",%ld,%ld", (long)f->current_ua, (long)f->power_uw);
    else printf(",,");
    putchar(',');
    if (cfg->limit_ma) printf("%lu", (unsigned long)cfg->limit_ma);
    putchar(',');
    if (valid) printf("%u", (unsigned)f->alarm);
    printf(",%s\r\n", ina_direction(cfg, status, f));
    fflush(stdout);
}

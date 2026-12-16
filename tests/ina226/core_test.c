/* Synthetic I2C vectors exercise the exact estimator, error paths and CSV. */
#include "ina226.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static InaConfig cfg;
static InaFrame f;
static uint16_t vector[41];
static unsigned count, fail_at;
static InaStatus injected;
static const uint8_t regs[] = {0xfe,0xff,0x00,0x05,0x06,0x01,0x02,0x06,0x01,0x02,0x06};

static void prep(void)
{
    const uint16_t defaults[] = {0x5449,0x2260,0x4127,0,8,400,2641,0,0xffff,2640,0};
    memset(vector, 0, sizeof(vector));
    memcpy(vector, defaults, sizeof(defaults));
    cfg = (InaConfig){.address = 0x40};
    count = 0;
    fail_at = UINT_MAX;
    injected = INA_TIMEOUT;
    memset(&f, 0xa5, sizeof(f));
}

static InaStatus read_reg(uint8_t address, uint8_t reg, uint16_t *word)
{
    assert(address == cfg.address && count < 41 && reg == regs[count < 5 ? count : 5+(count-5)%3]);
    if (count++ == fail_at) return injected;
    *word = vector[count-1];
    return INA_RAW;
}

static void check(InaStatus expected, unsigned calls, int emit)
{
    InaStatus result = ina_sample(&cfg, read_reg, &f);
    assert(expected == result && count == calls);
    if (emit) ina_csv_row(emit, emit * 200, &cfg, result, &f);
    if (!ina_estimate(result)) {
        assert(f.current_ua == 0 && f.power_uw == 0);
        assert(!*ina_direction(&cfg, result, &f));
    }
    if (!ina_valid(result))
        assert(!f.bus_uv && !f.shunt_nv && !f.alarm);
}

int main(void)
{
    ina_csv_header();
    prep(); check(INA_RAW,8,1);
    assert(f.shunt_nv == 1000000 && f.bus_uv == 3301250 && !f.alarm);
    prep(); cfg.shunt_uohm = 100000; cfg.limit_ma = 10;
    check(INA_EST,8,2);
    assert(f.current_ua == 10000 && f.power_uw == 33013 && f.alarm == INA_CURRENT_HIGH);
    assert(!*ina_direction(&cfg, INA_EST, &f));
    prep(); cfg.shunt_uohm = 100000; cfg.limit_ma = 10; cfg.polarity_checked = 1;
    vector[1] = 0x2261; vector[5] = 65536-400; cfg.address = 0x4f;
    check(INA_EST,8,3);
    assert(f.current_ua == -10000 && f.power_uw == -33013 && f.alarm == INA_CURRENT_HIGH);
    assert(!strcmp(ina_direction(&cfg, INA_EST, &f),"IN-_TO_IN+"));
    prep(); vector[7] = 8; check(INA_RAW,11,4);
    assert(f.shunt_nv == -2500 && f.bus_uv == 3300000);
    prep();
    for (unsigned j = 7; j < 41; j += 3) vector[j] = 8;
    check(INA_CHANGED,41,5);
    prep();
    for (unsigned j = 7; j < 40; j += 3) vector[j] = 8;
    vector[38] = 9; vector[39] = 2500;
    check(INA_RAW,41,0);
    assert(f.shunt == 9 && f.bus == 2500);
    prep(); vector[0] = 0xffff; check(INA_ID,1,6);
    prep(); vector[1] = 0x226f; check(INA_ID,2,0);
    prep(); vector[2] = 0x4120; check(INA_CONFIG,3,0);
    prep(); vector[3] = 4096; check(INA_CONFIG,4,0);
    prep(); vector[4] = 0; check(INA_NOT_READY,5,0);
    prep(); vector[4] = 12; check(INA_OVERFLOW,5,0);
    prep(); vector[4] = 9; check(INA_CONFIG,5,0);
    prep(); vector[7] = 4; check(INA_OVERFLOW,8,0);
    prep(); vector[7] = 16; check(INA_CONFIG,8,0);
    prep(); vector[5] = 32767; check(INA_SHUNT_RANGE,8,7);
    prep(); vector[5] = 32768; check(INA_SHUNT_RANGE,8,0);
    prep(); vector[6] = 2881; check(INA_BUS_RANGE,8,8);
    prep(); vector[6] = 0x8000; check(INA_BUS_RANGE,8,0);
    prep(); cfg.shunt_uohm = 1000; cfg.polarity_checked = 1;
    vector[5] = 32769; vector[6] = 2880;
    check(INA_EST,8,9);
    assert(f.current_ua == -81917500 && f.power_uw == -294903000);
    assert(f.alarm == (INA_SHUNT_HIGH | INA_BUS_HIGH));
    prep(); vector[5] = 0; vector[6] = 0; cfg.shunt_uohm = 1000000; cfg.polarity_checked = 1;
    check(INA_EST,8,10);
    assert(f.current_ua == 0 && f.power_uw == 0 && !strcmp(ina_direction(&cfg, INA_EST, &f),"UNCERTAIN"));
    prep(); vector[5] = 11; cfg.shunt_uohm = 1000000; cfg.polarity_checked = 1;
    check(INA_EST,8,0);
    assert(f.current_ua == 28 && !strcmp(ina_direction(&cfg, INA_EST, &f),"IN+_TO_IN-"));
    prep(); vector[5] = 65535; cfg.shunt_uohm = 1000000;
    check(INA_EST,8,0); assert(f.current_ua == -3 && f.power_uw == -8);
    prep(); cfg.address = 0x80; check(INA_PARAM,0,0);
    prep(); cfg.shunt_uohm = 999; check(INA_PARAM,0,0);
    prep(); cfg.shunt_uohm = 1000001; check(INA_PARAM,0,0);
    prep(); cfg.limit_ma = 10; check(INA_PARAM,0,0);
    prep(); cfg.polarity_checked = 1; check(INA_PARAM,0,0);
    prep(); cfg.shunt_uohm = 1000000; cfg.limit_ma = 71; check(INA_PARAM,0,0);
    for (unsigned i = 0; i < 41; ++i) {
        prep(); fail_at = i;
        for (unsigned j = 7; j < 41; j += 3) vector[j] = 8;
        check(INA_TIMEOUT,i+1,i==6 ? 11 : 0);
    }
    prep(); cfg.id_only = 1; check(INA_ID_ONLY,4,12);
    prep(); cfg.nominal_r100 = 1; cfg.shunt_uohm = 100000; cfg.limit_ma = 10;
    check(INA_R100,8,13); assert(f.current_ua == 10000 && f.alarm == 4);
    prep(); cfg.nominal_r100 = 1; cfg.shunt_uohm = 10000; check(INA_PARAM,0,0);
    prep(); cfg.id_only = 1; cfg.shunt_uohm = 10000; check(INA_PARAM,0,0);
    for (unsigned code = 0; code <= 65535; ++code) {
        /* Deterministic, full signed domain: both extreme supported resistances.
         * Reference is long double; production firmware is integer-only. */
        for (unsigned r = 1000; r <= 1000000; r *= 1000) {
            prep(); vector[5] = (uint16_t)code; cfg.shunt_uohm = r;
            if (code == 32767 || code == 32768) { check(INA_SHUNT_RANGE,8,0); continue; }
            check(INA_EST,8,0);
            int32_t signed_code = code > 32767 ? (int32_t)code - 65536 : (int32_t)code;
            long double i = (long double)signed_code * 2500000 / r;
            long double p = i * 3301250 / 1000000;
            assert(f.current_ua == (int32_t)(i >= 0 ? i + 0.5L : i - 0.5L));
            assert(f.power_uw == (int32_t)(p >= 0 ? p + 0.5L : p - 0.5L));
        }
    }
    fprintf(stderr,"PASS: SYNTHETIC 131072 signed/range vectors + error, retry, ID, alarm, units.\n");
}

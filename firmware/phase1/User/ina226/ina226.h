#ifndef CIRCUIT_CHECK_INA226_H
#define CIRCUIT_CHECK_INA226_H

#include <stdint.h>

/* Single-controller, isolated device. Returns a host-order word or an error.
 * No register-write or bus-scan operation is provided. */
typedef enum {
    INA_RAW, INA_EST, INA_LOCKED, INA_LINE_LOW, INA_INIT, INA_NACK,
    INA_BUSY, INA_TIMEOUT, INA_IO, INA_ID, INA_CONFIG, INA_OVERFLOW,
    INA_NOT_READY, INA_CHANGED, INA_BUS_RANGE, INA_SHUNT_RANGE, INA_PARAM,
    INA_ID_ONLY, INA_R100
} InaStatus;

typedef struct {
    uint32_t shunt_uohm;   /* 0 means unknown. */
    uint32_t limit_ma;     /* 0 means current alarm not configured. */
    uint8_t address;       /* Unshifted 7-bit address. */
    uint8_t polarity_checked;
    uint8_t id_only;
    uint8_t nominal_r100;
} InaConfig;

typedef struct {
    uint16_t manufacturer, die, config, cal, flags, shunt, bus;
    uint8_t have;          /* How many registers were actually read, in order. */
    int32_t bus_uv, shunt_nv, current_ua, power_uw;
    uint8_t alarm;
} InaFrame;

static inline int ina_estimate(InaStatus s) { return s == INA_EST || s == INA_R100; }
static inline int ina_valid(InaStatus s) { return s == INA_RAW || ina_estimate(s); }

typedef InaStatus (*InaRead)(uint8_t address, uint8_t reg, uint16_t *word);
enum { INA_BUS_HIGH = 1, INA_SHUNT_HIGH = 2, INA_CURRENT_HIGH = 4 };

InaStatus ina_sample(const InaConfig *cfg, InaRead read_word, InaFrame *out);
const char *ina_name(InaStatus status);
const char *ina_direction(const InaConfig *cfg, InaStatus status, const InaFrame *f);
void ina_csv_header(void);
void ina_csv_row(uint32_t seq, uint32_t tick, const InaConfig *cfg,
                 InaStatus status, const InaFrame *f);

#endif

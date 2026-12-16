#ifndef CIRCUIT_CHECK_ADC_UI_H
#define CIRCUIT_CHECK_ADC_UI_H

#include <stdint.h>
#include "probe_config.h"

#if PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE
#include "fixture.h"
void adc_ui_fixture(FixtureState state);
#endif

void adc_ui_init(void);
/* Primary value is a signed difference in dual mode, a voltage in single mode. */
void adc_ui_show(uint16_t red_mv, uint16_t black_mv, int32_t mv);
void adc_ui_invalid(uint8_t timeout);

#endif

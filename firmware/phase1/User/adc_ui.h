#ifndef CIRCUIT_CHECK_ADC_UI_H
#define CIRCUIT_CHECK_ADC_UI_H

#include <stdint.h>
#include "probe_config.h"

#if PROBE_HAS_FIXTURE
#include "fixture.h"
void adc_ui_fixture(FixtureState state);
#endif

void adc_ui_init(void);
#if PROBE_IS_LOCAL_TOUCH
int local_touch_enabled(void);
void adc_ui_local_hint(void);
#endif
/* Primary value is a signed difference in dual mode, a voltage in single mode. */
void adc_ui_show(uint16_t red_mv, uint16_t black_mv, int32_t mv);
void adc_ui_invalid(uint8_t timeout);

#endif

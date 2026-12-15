#ifndef CIRCUIT_CHECK_ADC_UI_H
#define CIRCUIT_CHECK_ADC_UI_H

#include <stdint.h>

void adc_ui_init(void);
void adc_ui_show(uint16_t red_mv, uint16_t black_mv, int32_t delta_mv);
void adc_ui_invalid(uint8_t timeout);

#endif

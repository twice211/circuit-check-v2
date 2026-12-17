#ifndef CIRCUIT_CHECK_RESISTANCE_UI_H
#define CIRCUIT_CHECK_RESISTANCE_UI_H

#include "resistance.h"
#include "BSP/LCD/lcd.h"
#include <stdio.h>
#include <string.h>

/* Separate screen for the dedicated image. Keep the vendor LCD driver and
 * avoid reusing the ordinary voltage display in this different wiring. */
static void ohm_ui_init(void)
{
    if (lcddev.width < 320 || lcddev.height < 240)
        return;
    lcd_clear(0xffff);
    g_back_color = 0xffff;
    char title[36];
#ifdef PROBE_OHM_SIMPLE
    snprintf(title, sizeof(title), "OHM SIMPLE / REF %u / UNCAL", (unsigned)PROBE_RREF_OHM);
#else
    snprintf(title, sizeof(title), "OHM / REF %u / UNCAL", (unsigned)PROBE_RREF_OHM);
#endif
    lcd_show_string(16, 12, lcddev.width - 32, 16, 16, title, 0x0256);
    lcd_show_string(16, lcddev.height - 32, lcddev.width - 32, 16, 16,
                    "ISOLATED RESISTOR ONLY / NO POWER", 0x9800);
}

static void ohm_ui_show(OhmResult result, int adc_ok, uint16_t s_mv, uint16_t x_mv)
{
    if (lcddev.width < 320 || lcddev.height < 240)
        return;
    static char previous[3][32];
    char line[3][32];
    snprintf(line[0], sizeof(line[0]), "%s", ohm_name(result.state));
    if (ohm_has_value(result))
        snprintf(line[1], sizeof(line[1]), "~ %lu ohm", (unsigned long)result.ohm);
    else
        strcpy(line[1], "-- ohm");
    if (adc_ok)
        snprintf(line[2], sizeof(line[2]), "S PA4 %u / X PA5 %u mV", (unsigned)s_mv, (unsigned)x_mv);
    else
        strcpy(line[2], "S PA4 -- / X PA5 -- mV");

    g_back_color = 0xffff;
    for (unsigned i = 0; i < 3; ++i)
    {
        if (!strcmp(previous[i], line[i]))
            continue;
        const uint16_t y = (uint16_t)(lcddev.height * (i + 1) / 5);
        const uint8_t size = i == 2 ? 16 : 32;
        lcd_fill(16, y, lcddev.width - 17, y + size - 1, 0xffff);
        lcd_show_string(16, y, lcddev.width - 32, size, size, line[i], i == 0 ? 0x9200 : 0x1128);
        strcpy(previous[i], line[i]);
    }
}
#endif

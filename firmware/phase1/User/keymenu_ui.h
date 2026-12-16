#ifndef CIRCUIT_CHECK_KEYMENU_UI_H
#define CIRCUIT_CHECK_KEYMENU_UI_H
#include "probe_config.h"
#include "board_keys.h"
#include <stdio.h>
#include <string.h>

enum { KM_BG = 0x08A4, KM_TILE = 0x11A7, KM_INK = 0xFFFF, KM_DIM = 0xB63B, KM_ACCENT = 0x4F36, KM_WARN = 0xFEA9 };
enum { ITEMS = 8 };
typedef struct { uint8_t cursor, detail; } KeyMenu;
static const char *const labels[ITEMS] = {
    "V  Voltage", "A  Current", "R  Resistance", "C  Capacitance",
    "L  Inductance", "D  Diode", "B  Continuity", "P  Power"
};
static const char *const reasons[ITEMS] = {
#if PROBE_IS_LOCAL
    "VOLTAGE / K1 OPEN",
#else
    "LOCKED / ADC OFF",
#endif
    "LOCKED / INA226 OFF",
    "LOCKED / NO TEST CURRENT", "LOCKED / NO TIMING CIRCUIT",
    "LOCKED / NOT SUPPORTED", "LOCKED / NO DIODE FIXTURE",
    "LOCKED / NO TEST CURRENT", "LOCKED / INA226 OFF"
};

/* ALIENTEK Explorer F407: see firmware/ec200u-demo/Drivers/BSP/KEY/key.{h,c}.
 * Active low on PE4, PE3, PE2. Leave PA0/WK_UP and all touch pins alone. */
static void init_keys(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOE_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_4 | GPIO_PIN_3 | GPIO_PIN_2;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOE, &gpio);
}

static uint8_t board_down(void)
{
    const uint32_t pressed = ~GPIOE->IDR;
    return ((pressed & GPIO_PIN_4) ? BK_NEXT : 0) |
           ((pressed & GPIO_PIN_3) ? BK_INFO : 0) |
           ((pressed & GPIO_PIN_2) ? BK_HOME : 0);
}

/* Values are fixed by the original LCD driver after lcd_display_dir(1).
 * Every string is one line; use transparent glyphs on an already filled tile. */
static uint16_t gap, font, top, bottom;

static void centered(uint16_t x, uint16_t y, uint16_t w, const char *s, uint16_t color)
{
    uint32_t width = strlen(s) * (font / 2U);
    if (width > w)
        return;
    x += (w - width) / 2U;
    while (*s) {
        lcd_show_char(x, y, *s++, font, 1, color);
        x += font / 2U;
    }
}

static void tile(unsigned index, unsigned active)
{
    uint16_t w = (lcddev.width - 3U * gap) / 2U;
    uint16_t h = (bottom - top) / 4U;
    uint16_t x = gap + (index % 2U) * (w + gap);
    uint16_t y = top + (index / 2U) * h;
    lcd_fill(x, y, x + w - 1U, y + h - gap - 1U, active ? KM_ACCENT : KM_TILE);
    centered(x, y + (h - gap - font) / 2U, w, labels[index], active ? KM_BG : KM_DIM);
}

static void status(const KeyMenu *menu)
{
    lcd_fill(0, bottom, lcddev.width - 1U, bottom + font - 1U, KM_BG);
    centered(0, bottom, lcddev.width,
#if PROBE_IS_LOCAL
             menu->cursor == 0 || menu->detail ? reasons[menu->cursor] : "LOCKED / K1 INFO", KM_WARN);
#else
             menu->detail ? reasons[menu->cursor] : "ALL LOCKED / NO MEASUREMENT", KM_WARN);
#endif
}

static int start_screen(void)
{
    char id[40];
    if (lcddev.width < 320U || lcddev.height < 240U)
        return 0;
    gap = lcddev.width >= 720U && lcddev.height >= 400U ? 12U : 6U;
    font = gap == 12U ? 24U : 16U;
    top = 2U * font + 3U * gap;
    bottom = lcddev.height - (2U * font + 2U * gap);
    lcd_clear(KM_BG);
#if PROBE_IS_LOCAL
    centered(0, gap, lcddev.width, "CIRCUITCHECK / OFFLINE / S2", KM_INK);
#else
    centered(0, gap, lcddev.width, "KEY TEST / TOUCH OFF / 4G OFF", KM_INK);
#endif
    snprintf(id, sizeof id, "LCD 0x%04X   %u x %u", (unsigned)lcddev.id,
             (unsigned)lcddev.width, (unsigned)lcddev.height);
    centered(0, 2U * gap + font, lcddev.width, id, KM_DIM);
    for (unsigned i = 0; i < ITEMS; ++i)
        tile(i, i == 0);
#if PROBE_IS_LOCAL
    centered(0, bottom + font + gap, lcddev.width, "K0 NEXT   K1 OK   K2 BACK", KM_INK);
#else
    centered(0, bottom + font + gap, lcddev.width, "K0 NEXT   K1 INFO   K2 HOME", KM_INK);
#endif
    return 1;
}

static void navigate(KeyMenu *menu, uint8_t key)
{
    unsigned previous = menu->cursor;
    switch (key) {
    case BK_NEXT:
        menu->cursor = (menu->cursor + 1U) % ITEMS;
        menu->detail = 0;
        break;
    case BK_INFO:
        menu->detail = !menu->detail;
        break;
    case BK_HOME:
        menu->cursor = menu->detail = 0;
        break;
    default:
        return;
    }
    if (previous != menu->cursor) {
        tile(previous, 0);
        tile(menu->cursor, 1);
    }
    status(menu);
}

#endif

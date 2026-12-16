/* Test double for the local mode only. No UART/USB device or network use.
 * The tick vector is the project's own SysTick_Handler, not a test copy. */
#include "BSP/LCD/lcdfont.h"
#define HAL_IncTick() (++simulated_ms)
#include "stm32f4xx_it.c"

static struct { uint32_t IDR; } port_e = {UINT32_MAX};
#define GPIOE (&port_e)
enum { GPIO_PIN_2 = 4, GPIO_PIN_3 = 8, GPIO_MODE_INPUT = 0, GPIO_PULLUP = 1 };
static unsigned gpio_enabled, gpio_a, gpio_e;
#define __HAL_RCC_GPIOE_CLK_ENABLE() (++gpio_enabled)
#define HAL_GPIO_Init(port, cfg) gpio_init((uintptr_t)(port), cfg)
#if PROBE_IS_LOCAL_TOUCH
#include "local_touch_board_hw.h"
#endif
static void gpio_init(uintptr_t port, GPIO_InitTypeDef *g)
{
    if (port == GPIOA) {
        assert(g->Pin == GPIO_PIN_4 && g->Mode == GPIO_MODE_ANALOG && !g->Pull);
        ++gpio_a;
#if PROBE_IS_LOCAL_TOUCH
    } else if (port!=(uintptr_t)GPIOE) {
        touch_gpio_init(port,g);
#endif
    } else {
        assert(port == (uintptr_t)GPIOE && gpio_enabled == 1 && g->Pin == 0x1CU);
        assert(g->Mode == GPIO_MODE_INPUT && g->Pull == GPIO_PULLUP);
        ++gpio_e;
    }
}

static struct { uint16_t width, height, id; } lcddev = {0, 0, 0xABCD};
static uint16_t g_back_color;
static uint16_t image[480][800];
static unsigned screen_count, menu_count, hint_count;
static unsigned next_x, prev_y;
static char overlay[72];

static void lcd_fill(unsigned x, unsigned y, unsigned x1, unsigned y1, uint32_t color)
{
    assert(x <= x1 && x1 < lcddev.width && y <= y1 && y1 < lcddev.height);
    for (unsigned j = y; j <= y1; ++j)
        for (unsigned i = x; i <= x1; ++i)
            image[j][i] = color;
}

static void lcd_clear(uint16_t color)
{
    ++screen_count;
    lcd_fill(0, 0, lcddev.width - 1, lcddev.height - 1, color);
}

static void lcd_color_fill(unsigned x, unsigned y, unsigned x1, unsigned y1, uint16_t *pixels)
{
    assert(x <= x1 && x1 < lcddev.width && y <= y1 && y1 < lcddev.height);
    assert(pixels && (x1 - x + 1) * (y1 - y + 1) <= 2048);
    for (unsigned j = y; j <= y1; ++j)
        for (unsigned i = x; i <= x1; ++i)
            image[j][i] = *pixels++;
}

static void lcd_show_char(unsigned x, unsigned y, char c, unsigned size, unsigned transparent,
                          uint16_t color)
{
    assert(x + size / 2 <= lcddev.width && y + size <= lcddev.height);
    assert((size == 16 || size == 24 || size == 32) && c >= ' ' && c <= '~');
    const unsigned char *glyph = size == 16 ? asc2_1608[c-' '] :
                                 size == 24 ? asc2_2412[c-' '] : asc2_3216[c-' '];
    for (unsigned dx = 0; dx < size / 2; ++dx)
        for (unsigned dy = 0; dy < size; ++dy)
            if (glyph[(dx*size+dy)/8] & (0x80U >> (dy%8)))
                image[y+dy][x+dx] = color;
            else if (!transparent)
                image[y+dy][x+dx] = g_back_color;
    if (transparent) {
        if (x != next_x || y != prev_y) overlay[0] = 0;
        next_x = x + size / 2;
        prev_y = y;
        size_t n = strlen(overlay);
        assert(n + 1 < sizeof(overlay));
        overlay[n] = c;
        overlay[n+1] = 0;
        if (!strcmp(overlay, "CIRCUITCHECK / OFFLINE / S2"))
            ++menu_count;
    }
}

static void lcd_show_string(unsigned x, unsigned y, unsigned w, unsigned h,
                            unsigned size, char *s, uint16_t color)
{
    assert(x+w <= lcddev.width && y+h <= lcddev.height);
    assert(h >= size && strlen(s) * size / 2 <= w);
    if (!strcmp(s, "S2 / K0 MENU")) ++hint_count;
    for (; *s; s++, x += size / 2)
        lcd_show_char(x, y, *s, size, 0, color);
}

#include "adc_ui.c"
static void next_interrupt(void);
static void end_sample(void);
#define __WFI() next_interrupt()
#define LED0_TOGGLE() end_sample()

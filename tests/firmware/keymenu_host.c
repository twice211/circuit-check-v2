/* Synthetic GPIO, SysTick and LCD. Compile the actual target entry and the
 * original LCD font, not a second copy of its application state machine. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BSP/LCD/lcdfont.h"

static struct { uint16_t width, height, id; } lcddev;
static struct { uint32_t IDR; } port_e;
typedef struct { uint32_t Pin, Mode, Pull; } GPIO_InitTypeDef;
enum { GPIO_PIN_2 = 4, GPIO_PIN_3 = 8, GPIO_PIN_4 = 16,
       GPIO_MODE_INPUT = 0, GPIO_PULLUP = 1 };
#define GPIOE (&port_e)
static unsigned gpio_enabled, gpio_ok, draw_count, clear_count, line_count;
static uint32_t systick;
static uint16_t image[480][800];
static char last_line[128];
static unsigned line_y, line_x;
#define __HAL_RCC_GPIOE_CLK_ENABLE() (gpio_enabled++)
#define HAL_Init() ((void)0)
#define delay_init(n) assert((n) == 168)
#define usart_init(n) assert((n) == 115200)
#define sys_stm32_clock_init(n,m,p,q) assert((n)==336 && (m)==8 && (p)==2 && (q)==7)
#define lcd_init() ((void)0)
#define lcd_display_dir(n) assert((n) == 1)
#define HAL_GetTick() (systick)
static void HAL_GPIO_Init(void *port, GPIO_InitTypeDef *gpio)
{
    assert(gpio_enabled == 1 && port == GPIOE && gpio->Pin == 0x1CU);
    assert(gpio->Mode == GPIO_MODE_INPUT && gpio->Pull == GPIO_PULLUP);
    ++gpio_ok;
}

static void lcd_fill(unsigned x0, unsigned y0, unsigned x1, unsigned y1, uint32_t color)
{
    assert(x0 <= x1 && x1 < lcddev.width && y0 <= y1 && y1 < lcddev.height);
    for (unsigned y = y0; y <= y1; ++y)
        for (unsigned x = x0; x <= x1; ++x)
            image[y][x] = (uint16_t)color;
    ++draw_count;
}

static void lcd_clear(uint16_t color)
{
    lcd_fill(0, 0, lcddev.width - 1U, lcddev.height - 1U, color);
    ++clear_count;
}

static void lcd_show_char(unsigned x, unsigned y, char c, unsigned size, unsigned overlay,
                          uint16_t color)
{
    assert((size == 16 || size == 24) && overlay == 1 && c >= ' ' && c <= '~');
    assert(x + size/2 < lcddev.width && y + size < lcddev.height);
    const unsigned char *glyph = size == 16 ? asc2_1608[c-' '] : asc2_2412[c-' '];
    for (unsigned dx = 0; dx < size/2; ++dx)
        for (unsigned dy = 0; dy < size; ++dy)
            if (glyph[(dx*size+dy)/8] & (0x80U >> (dy%8)))
                image[y+dy][x+dx] = color;
    if (x != line_x || y != line_y) {
        last_line[0] = 0;
        ++line_count;
    }
    line_x = x + size/2;
    line_y = y;
    size_t length = strlen(last_line);
    assert(length < sizeof last_line - 1);
    last_line[length] = c;
    last_line[length + 1] = 0;
}

static void interrupt_tick(void);
#define __WFI() interrupt_tick()
#define main keymenu_entry
#include "keymenu_main.c"
#undef main

static void check_keys(void)
{
    BoardKeys b = board_keys_begin(UINT32_MAX - 50U);
    uint32_t t = b.last_ms;
    /* Assert every poll, including the transition through tick rollover. */
    for (int i = 0; i < 26; ++i)
        assert(!board_keys_poll(&b, ++t, 0));
    for (int i = 0; i < 25; ++i)
        assert(!board_keys_poll(&b, ++t, BK_NEXT));
    assert(board_keys_poll(&b, ++t, BK_NEXT) == BK_NEXT);
    for (int i = 0; i < 80; ++i)
        assert(!board_keys_poll(&b, ++t, i < 40 ? BK_NEXT : BK_INFO));
    for (int i = 0; i < 30; ++i)
        assert(!board_keys_poll(&b, ++t, 0));
    /* A long gap during a press must never be credited as stable input. */
    assert(!board_keys_poll(&b, ++t, BK_NEXT));
    t += 60;
    for (int i = 0; i < 50; ++i)
        assert(!board_keys_poll(&b, ++t, BK_NEXT));
    for (unsigned i = 0; i < 8U; ++i) {
        port_e.IDR = ~((i&1U ? 16U:0U) | (i&2U ? 8U:0U) | (i&4U ? 4U:0U));
        assert(board_down() == i);
    }
}

/* Force the firmware to read an active-low key sequence once per millisecond. */
static void interrupt_tick(void)
{
    static unsigned ms;
    ++ms;
    ++systick;
    assert(gpio_ok == 1);
    if (lcddev.width < 320 || lcddev.height < 240) {
        assert(!draw_count && !line_count);
        if (ms == 150) exit(0);
        return;
    }
    assert(clear_count == 1);
    unsigned mask = 0U;
    if (ms < 40) mask = 16;                      /* held at boot */
    if (ms >= 85 && ms < 100) mask = 16;         /* bounce */
    if (ms >= 140 && ms < 165) mask = 16 | 8;   /* chord */
    if (ms >= 165 && ms < 215) mask = 8;         /* no release yet */
    if (ms >= 260 && ms < 500) mask = 16;        /* K0 next, long hold */
    if (ms >= 550 && ms < 590) mask = 8;         /* K1 info */
    if (ms >= 640 && ms < 680) mask = 4;         /* K2 home */
    port_e.IDR = ~mask;
    if (ms == 1) {
        assert(draw_count == 10 && line_count == 12);
        assert(!strcmp(last_line, "ALL LOCKED / NO MEASUREMENT"));
    }
    if (ms == 285) assert(draw_count == 10);
    if (ms == 286 || ms == 550) {
        assert(draw_count == 13 && line_count == 15);
        assert(image[top][gap] == KM_TILE && image[top][lcddev.width - gap - 2] == KM_ACCENT);
    }
    if (ms == 576) {
        assert(draw_count == 14 && line_count == 16);
        assert(!strcmp(last_line, "LOCKED / INA226 OFF"));
    }
    if (ms == 720) {
        assert(draw_count == 17 && line_count == 19);
        assert(!strcmp(last_line, "ALL LOCKED / NO MEASUREMENT"));
        assert(image[top][gap] == KM_ACCENT && image[top][lcddev.width - gap - 2] == KM_TILE);
        uint16_t before[480][800];
        memcpy(before, image, sizeof image);
        KeyMenu test = {0};
        for (unsigned i = 0; i < ITEMS; ++i) {
            navigate(&test, BK_INFO);
            assert(test.cursor == i && test.detail && !strcmp(last_line, reasons[i]));
            assert(!strncmp(last_line, "LOCKED / ", 9U));
            navigate(&test, BK_INFO);
            assert(!test.detail);
            navigate(&test, BK_NEXT);
        }
        assert(test.cursor == 0 && memcmp(before, image, sizeof image) == 0);
        if (getenv("KEYMENU_RGB565")) {
            FILE *f = fopen(getenv("KEYMENU_RGB565"), "wb");
            assert(f);
            for (unsigned y = 0; y < lcddev.height; ++y)
                assert(fwrite(image[y], sizeof(uint16_t), lcddev.width, f) == lcddev.width);
            assert(!fclose(f));
        }
        exit(0);
    }
}

int main(int argc, char *argv[])
{
    assert(argc == 3);
    lcddev.width = (uint16_t)atoi(argv[1]);
    lcddev.height = (uint16_t)atoi(argv[2]);
    assert(lcddev.width <= 800 && lcddev.height <= 480);
    lcddev.id = 0xABCD; /* deliberately synthetic, never a touch ID */
    check_keys();
    return keymenu_entry();
}

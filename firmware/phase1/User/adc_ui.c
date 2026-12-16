#include "adc_ui.h"
#include "probe_config.h"
#include "BSP/LCD/lcd.h"
#include <stdio.h>
#include <string.h>
#if PROBE_IS_LOCAL_TOUCH
#include "local_touch_layout.h"
#endif

#define RGB565(r, g, b) (((r & 0xf8U) << 8) | ((g & 0xfcU) << 3) | ((b) >> 3))
#define PAGE     RGB565(236, 240, 246)
#define CARD     RGB565(255, 255, 255)
#define INK      RGB565(28, 28, 30)
#define SECOND   RGB565(103, 106, 114)
#define BADGE_BLUE     RGB565(0, 103, 224)
#define TINT     RGB565(229, 242, 255)
#define BLIT_ROWS 8U
#define BLIT_WIDTH 256U

typedef struct
{
    uint16_t width;
    uint16_t height;
    const uint8_t *bits;
} Glyph;

#include "adc_ui_glyphs.h"

typedef struct
{
    uint16_t number_x[4];
    uint16_t number_y;
    uint16_t number_height;
    uint16_t raw_x;
    uint16_t raw_y;
    uint16_t raw_width;
    uint16_t raw_height;
    uint16_t last_mv[2];
    uint16_t sign_x, second_x;
    uint8_t sign_state;
    uint8_t last_digits[4];
#if PROBE_HAS_FIXTURE
    uint8_t last_fixture;
#endif
    uint8_t ready;
} Panel;

static Panel panel;
static uint16_t blit_pixels[BLIT_ROWS * BLIT_WIDTH];

static void rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    lcd_fill(x, y, x + w - 1, y + h - 1, color);
}

static void rounded_card(uint16_t x, uint16_t y, uint16_t w,
                         uint16_t h, uint16_t r, uint16_t color)
{
    uint16_t row;
    rect(x, y + r, w, h - 2 * r, color);
    for (row = 0; row < r; ++row)
    {
        uint16_t trim = 0;
        const uint16_t dy = r - row - 1;
        while ((r - trim) * (r - trim) + dy * dy > r * r)
            ++trim;
        rect(x + trim, y + row, w - 2 * trim, 1, color);
        rect(x + trim, y + h - row - 1, w - 2 * trim, 1, color);
    }
}

static uint16_t scaled_width(const Glyph *glyph, uint16_t height)
{
    return (uint16_t)((uint32_t)glyph->width * height / glyph->height);
}

static uint16_t blend_565(uint16_t bg, uint16_t fg, unsigned int a)
{
    const unsigned int b = 3 - a;
    const unsigned int red = ((bg >> 11) * b + (fg >> 11) * a + 1) / 3;
    const unsigned int green = (((bg >> 5) & 63) * b + ((fg >> 5) & 63) * a + 1) / 3;
    const unsigned int blue = ((bg & 31) * b + (fg & 31) * a + 1) / 3;
    return (uint16_t)((red << 11) | (green << 5) | blue);
}

static uint16_t draw_glyph(uint16_t x, uint16_t y, const Glyph *glyph,
                           uint16_t height, uint16_t fg, uint16_t bg)
{
    uint16_t width = scaled_width(glyph, height);
    uint16_t palette[4];
    uint16_t top, row, col;
    unsigned int i;

    if (width == 0 || width > BLIT_WIDTH)
        return 0;
    for (i = 0; i < 4; ++i)
        palette[i] = blend_565(bg, fg, i);

    for (top = 0; top < height; top += BLIT_ROWS)
    {
        uint16_t rows = height - top;
        if (rows > BLIT_ROWS)
            rows = BLIT_ROWS;
        for (row = 0; row < rows; ++row)
        {
            uint32_t source_row = (uint32_t)(top + row) * glyph->height / height;
            for (col = 0; col < width; ++col)
            {
                uint32_t offset = source_row * glyph->width +
                                  (uint32_t)col * glyph->width / width;
                unsigned int alpha = (glyph->bits[offset / 4] >> (2 * (offset % 4))) & 3U;
                blit_pixels[row * width + col] = palette[alpha];
            }
        }
        lcd_color_fill(x, y + top, x + width - 1, y + top + rows - 1, blit_pixels);
    }
    return width;
}

static void draw_label(uint16_t x, uint16_t y, const Glyph *glyph,
                       uint16_t height, uint16_t available, uint16_t fg, uint16_t bg)
{
    if (scaled_width(glyph, height) > available)
        height = (uint16_t)((uint32_t)available * glyph->height / glyph->width);
    if (height)
        draw_glyph(x, y, glyph, height, fg, bg);
}

#if PROBE_IS_LOCAL_TOUCH
/* fixed geometry for the confirmed 5510 screen; other panels use key hint */
void adc_ui_local_hint(void)
{
    const uint16_t w=lcddev.width, h=lcddev.height;
    if (w<320U || h<240U) return;
    if (local_touch_enabled()) {
        lcd_fill(TP_MENU_LEFT, TP_MENU_TOP, TP_MENU_RIGHT, TP_MENU_BOTTOM, BADGE_BLUE);
        g_back_color=BADGE_BLUE;
        lcd_show_string(TP_MENU_LEFT+30U, TP_MENU_TOP+12U, 120U, 24U, 24U,
                        "TOUCH MENU", CARD);
    } else {
        if (w==TP_WIDTH && h==TP_HEIGHT)
            lcd_fill(TP_MENU_LEFT, TP_MENU_TOP, TP_MENU_RIGHT, TP_MENU_BOTTOM, CARD);
        const uint8_t size=w>=600U ? 24U : 16U;
        const uint16_t width=(sizeof("S2 / K0 MENU")-1U)*size/2U;
        g_back_color=CARD;
        lcd_show_string(w-w/23U-w/34U-width, h/6U+8U+w/34U, width, size, size,
                        "S2 / K0 MENU", BADGE_BLUE);
    }
    g_back_color=CARD;
}
#endif

void adc_ui_init(void)
{
    const uint16_t w = lcddev.width, h = lcddev.height;
    const uint16_t margin = w / 23, pad = w / 34;
    const uint16_t top = h / 6 + 8, split = h * 68 / 100;
    const uint16_t stats_y = split + 11, h_stats = h - margin - stats_y;
    const uint16_t gap = w / 43, card_width = (w - 2 * margin - 2 * gap) / 3;
    const uint16_t radius = h / 30;
    const uint16_t header_height = h >= 320 ? 33 : 24;
    const uint16_t label_height = h >= 320 ? 20 : 14;
#if !PROBE_HAS_FIXTURE
    const uint16_t badge_height = h >= 320 ? 36 : 27;
    const uint16_t badge_width = scaled_width(&channel, label_height) + 24;
    const uint16_t badge_x = w - margin - badge_width;
    const uint16_t badge_y = margin / 2 + 5;
#endif
    const uint16_t label_y = stats_y + pad;
    uint16_t x, dot_width, digit_width, number_gap, unit_height;
    unsigned int i;

    panel.ready = 0;
    if (w < 320 || h < 240)
        return;

    panel.number_y = top + (split - top) * 39 / 100;
    panel.number_height = (split - top) / 2;
    panel.raw_x = margin + pad;
    panel.raw_y = label_y + label_height + 7;
    panel.raw_width = card_width - 2 * pad;
    panel.raw_height = h >= 320 ? 32 : 21;
    digit_width = scaled_width(&number_glyphs[0], panel.number_height);
    number_gap = w >= 600 ? 5 : 2;
    dot_width = scaled_width(&number_glyphs[10], panel.number_height);
    unit_height = panel.number_height / 2;

    lcd_clear(PAGE);
    draw_glyph(margin, margin / 2 + 5, &title, header_height, INK, PAGE);
#if PROBE_HAS_FIXTURE
    panel.last_fixture = UINT8_MAX;  /* Paint the first frame even on an ADC error. */
#else
    rounded_card(badge_x, badge_y, badge_width, badge_height, (badge_height - 1) / 2, TINT);
    draw_glyph(badge_x + 12, badge_y + (badge_height - label_height) / 2,
               &channel, label_height, BADGE_BLUE, TINT);
#endif

    rounded_card(margin, top, w - 2 * margin, split - top, radius, CARD);
#if PROBE_DIAG_MODE == PROBE_DIAG_PA5_ONLY || PROBE_DIAG_MODE == PROBE_DIAG_PA4_ONLY
    g_back_color = CARD;
    lcd_show_string(margin + pad, top + pad, 96, 16, 16,
                    PROBE_DIAG_MODE == PROBE_DIAG_PA5_ONLY ? "PA5 ONLY" : "PA4 ONLY", INK);
#else
    draw_glyph(margin + pad, top + pad, &voltage_label, label_height + 4, SECOND, CARD);
#if PROBE_IS_LOCAL_TOUCH
    adc_ui_local_hint();
#elif PROBE_IS_LOCAL
    const uint8_t hint_size = w >= 600U ? 24U : 16U;
    const uint16_t hint_width = (sizeof("S2 / K0 MENU") - 1U) * hint_size / 2U;
    g_back_color = CARD;
    lcd_show_string(w - margin - pad - hint_width, top + pad, hint_width,
                    hint_size, hint_size, "S2 / K0 MENU", BADGE_BLUE);
#endif
#endif
    panel.sign_x = margin + pad;
    x = panel.sign_x + w / 12;
    for (i = 0; i < 4; ++i)
    {
        panel.number_x[i] = x;
        x += digit_width + number_gap;
        if (i == 0)
        {
            draw_glyph(x, panel.number_y, &number_glyphs[10], panel.number_height, INK, CARD);
            x += dot_width + number_gap;
        }
    }
    draw_glyph(x + pad / 2, panel.number_y + panel.number_height - unit_height,
               &number_glyphs[11], unit_height, SECOND, CARD);

    for (i = 0; i < 3; ++i)
        rounded_card(margin + i * (card_width + gap), stats_y, card_width, h_stats, radius, CARD);
    draw_label(panel.raw_x, label_y, &raw_label, label_height, panel.raw_width, SECOND, CARD);
    x = panel.raw_x + card_width + gap;
    draw_label(x, label_y, &sample_label, label_height, panel.raw_width, SECOND, CARD);
    panel.second_x = x;
    x += card_width + gap;
    draw_label(x, label_y, &reference_label, label_height, panel.raw_width, SECOND, CARD);
    char reference[12];
    snprintf(reference, sizeof(reference), "%u.%03u V", PROBE_VREF_MV / 1000, PROBE_VREF_MV % 1000);
    g_back_color = CARD;
    lcd_show_string(x, panel.raw_y, panel.raw_width, 16, 16, reference, INK);

#if PROBE_DIAG_MODE == PROBE_DIAG_PA5_ONLY || PROBE_DIAG_MODE == PROBE_DIAG_PA4_ONLY
    x = PROBE_DIAG_MODE == PROBE_DIAG_PA5_ONLY ? panel.second_x : panel.raw_x;
    lcd_show_string(x, panel.raw_y, panel.raw_width, 16, 16, "OFF", SECOND);
#endif

    memset(panel.last_digits, UINT8_MAX, sizeof(panel.last_digits));
    panel.last_mv[0] = panel.last_mv[1] = UINT16_MAX;
    panel.sign_state = 0;
    panel.ready = 1;
}

#if PROBE_HAS_FIXTURE
/* Replace only the upper-right badge. Repaint its whole footprint so a
 * long SUSPECT_OPEN label cannot leave trailing letters on shorter ones. */
void adc_ui_fixture(FixtureState state)
{
    if (!panel.ready || panel.last_fixture == state)
        return;

    const uint16_t w = lcddev.width, h = lcddev.height, margin = w / 23;
    const uint8_t size = w >= 600 && h >= 320 ? 32 : (w >= 400 ? 24 : 16);
    const uint16_t height = h >= 320 ? 36 : 27;
    const uint16_t width = (sizeof("SUSPECT_OPEN") - 1) * size / 2 + 24;
    const uint16_t x = w - margin - width, y = margin / 2 + 5;
    const uint16_t bg = state == FIXTURE_NORMAL ? RGB565(0, 112, 75) :
                        state == FIXTURE_SUSPECT_OPEN ? RGB565(176, 35, 44) :
                        RGB565(144, 88, 0);
    char label[sizeof("SUSPECT_OPEN")];
    snprintf(label, sizeof(label), "%s", fixture_name(state));
    const uint16_t text_width = strlen(label) * size / 2;
    rounded_card(x, y, width, height, (height - 1) / 2, bg);
    g_back_color = bg;
    lcd_show_string(x + (width - text_width) / 2, y + (height - size) / 2,
                    text_width, size, size, label, CARD);
    g_back_color = CARD;
    panel.last_fixture = (uint8_t)state;
}
#endif

static void show_probe(uint16_t x, uint16_t mv, unsigned int probe)
{
    char label[10];
    if (panel.last_mv[probe] == mv)
        return;
    rect(x, panel.raw_y, panel.raw_width, panel.raw_height, CARD);
    snprintf(label, sizeof(label), "%u.%03u V", (unsigned int)(mv / 1000),
             (unsigned int)(mv % 1000));
    g_back_color = CARD;
    lcd_show_string(x, panel.raw_y, panel.raw_width, 16, 16, label, INK);
    panel.last_mv[probe] = mv;
}

void adc_ui_show(uint16_t red_mv, uint16_t black_mv, int32_t mv)
{
    if (!panel.ready || red_mv > PROBE_VREF_MV || black_mv > PROBE_VREF_MV ||
        mv < -(int32_t)PROBE_VREF_MV || mv > (int32_t)PROBE_VREF_MV)
        return;

    const uint8_t negative = mv < 0;
    const uint16_t value = (uint16_t)(negative ? -mv : mv);
    const uint8_t digits[4] = {value / 1000, value / 100 % 10, value / 10 % 10, value % 10};
    if (panel.sign_state != negative)
    {
        rect(panel.sign_x, panel.number_y + panel.number_height / 2,
             (panel.number_x[0] - panel.sign_x) * 2 / 3, 4, negative ? INK : CARD);
        panel.sign_state = negative;
    }
    for (unsigned int i = 0; i < 4; ++i)
    {
        if (digits[i] != panel.last_digits[i])
        {
            draw_glyph(panel.number_x[i], panel.number_y, &number_glyphs[digits[i]],
                       panel.number_height, INK, CARD);
            panel.last_digits[i] = digits[i];
        }
    }
    if (PROBE_DIAG_MODE != PROBE_DIAG_PA4_ONLY)
        show_probe(panel.raw_x, red_mv, 0);
    if (PROBE_DIAG_MODE != PROBE_DIAG_PA5_ONLY)
        show_probe(panel.second_x, black_mv, 1);
}

void adc_ui_invalid(uint8_t timeout)
{
    uint8_t state = timeout ? 3 : 2;
    char *message = timeout ? "Timeout" : "Invalid";
    if (!panel.ready || panel.sign_state == state)
        return;
    uint16_t width = scaled_width(&number_glyphs[0], panel.number_height);
    rect(panel.sign_x, panel.number_y + panel.number_height / 2,
         (panel.number_x[0] - panel.sign_x) * 2 / 3, 4, CARD);
    for (unsigned int i = 0; i < 4; ++i)
    {
        rect(panel.number_x[i], panel.number_y, width, panel.number_height, CARD);
        rect(panel.number_x[i] + width / 4, panel.number_y + panel.number_height / 2,
             width / 2, 4, SECOND);
    }
    if (PROBE_DIAG_MODE != PROBE_DIAG_PA4_ONLY)
        rect(panel.raw_x, panel.raw_y, panel.raw_width, panel.raw_height, CARD);
    if (PROBE_DIAG_MODE != PROBE_DIAG_PA5_ONLY)
        rect(panel.second_x, panel.raw_y, panel.raw_width, panel.raw_height, CARD);
    g_back_color = CARD;
    if (PROBE_DIAG_MODE != PROBE_DIAG_PA4_ONLY)
        lcd_show_string(panel.raw_x, panel.raw_y, panel.raw_width, 16, 16, message, SECOND);
    if (PROBE_DIAG_MODE != PROBE_DIAG_PA5_ONLY)
        lcd_show_string(panel.second_x, panel.raw_y, panel.raw_width, 16, 16, message, SECOND);
    memset(panel.last_digits, UINT8_MAX, sizeof(panel.last_digits));
    panel.last_mv[0] = panel.last_mv[1] = UINT16_MAX;
    panel.sign_state = state;
}

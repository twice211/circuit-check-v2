/* Host only. All ADC values and tick counts are synthetic, never bench readings.
 * Include the actual application sources; replace only HAL/BSP peripherals. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "probe_config.h"
typedef enum { HAL_OK, HAL_ERROR, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef struct { uint32_t Channel, Rank, SamplingTime; } ADC_ChannelConfTypeDef;
typedef struct { uint32_t Pin, Mode, Pull; } GPIO_InitTypeDef;
typedef int ADC_HandleTypeDef;
ADC_HandleTypeDef g_adc_handle;
enum { ADC_CHANNEL_4 = 4, ADC_CHANNEL_5 = 5, ADC_SAMPLETIME_480CYCLES = 480,
       GPIO_PIN_4 = 16, GPIOA = 1, GPIO_MODE_ANALOG = 3, GPIO_NOPULL = 0 };
#define RED_ACTIVE (PROBE_DIAG_MODE != PROBE_DIAG_PA4_ONLY)
#define BLACK_ACTIVE (PROBE_DIAG_MODE != PROBE_DIAG_PA5_ONLY)
static unsigned frame = 1, configured, starts, stops, ch, conversion;
static unsigned first_channel = RED_ACTIVE ? 5 : 4;
static unsigned last_channel = BLACK_ACTIVE ? 4 : 5;
static uint32_t HAL_GetTick(void) { return 1000U + (frame - 1U) * 137U; }

static HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *adc, ADC_ChannelConfTypeDef *c)
{
    assert(adc == &g_adc_handle && c->Rank == 1 && c->SamplingTime == 480);
    assert(c->Channel == (configured ? last_channel : first_channel));
    ++configured;
    ch = c->Channel;
    conversion = 0;
    return ((frame == 3 || frame == 20) && ch == last_channel) ? HAL_ERROR : HAL_OK;
}
static HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *adc)
{
    assert(adc == &g_adc_handle && starts == stops);
    ++starts;
    ++conversion;
    return (frame == 6 && ch == first_channel) ? HAL_ERROR : HAL_OK;
}
static HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *adc, uint32_t timeout)
{
    assert(adc == &g_adc_handle && timeout == 10 && starts == stops + 1);
    return ((frame == 2 || frame == 13) && ch == first_channel && conversion == 3)
           ? HAL_TIMEOUT : HAL_OK;
}
static uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *adc)
{
    assert(adc == &g_adc_handle && starts == stops + 1);
    if (frame == 4 && ch == last_channel && conversion == 5) return 4096;
    if (conversion == 1) return ch == 5 ? 4095 : 0;  /* discarded */
    if (frame == 7) return ch == 5 ? 4095 : 0;
    if (frame == 8) return 0;
    if (frame == 9 && ch == 5) return conversion == 3 ? 4000 : 10;
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
    /* Synthetic (S, X) input pairs for the passive resistance fixture. */
    if (frame >= 10)
    {
        if (frame <= 12) return ch == 4 ? 1638 : 819;  /* 10k */
        if (frame <= 16) return 2048;                 /* open, timeout at 13 */
        if (frame <= 19) return ch == 4 ? 1365 : 0;    /* short */
        if (frame <= 23) return ch == 4 ? 2020 : 1964; /* over, ADC error at 20 */
        if (frame <= 26) return ch == 4 ? 1379 : 40;   /* grey */
        if (frame == 27) return ch == 4 ? 1638 : (conversion == 2 ? 849 : 819);
        if (frame == 28) return ch == 4 ? 2048 : 2060;
        if (frame <= 31) return ch == 4 ? 1528 : 488;
        if (frame <= 34) return ch == 4 ? 1638 : 819;
        if (frame <= 37) return ch == 4 ? 1408 : 128;
        return ch == 4 ? 819 : 1638; /* reversed wires */
    }
#else
    /* Only fixture mode continues past frame 9. Normal -> red low -> normal,
       with a red timeout (13), black error (20) and missing reference (24). */
    if (frame >= 10)
    {
        if (ch == 4) return frame == 24 ? 0 : 1350;
        return frame >= 17 && frame <= 24 ? 10 : 2700;
    }
#endif
    return (ch == 5 ? 0 : 1300) + conversion - 1;
}
static HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *adc)
{
    assert(adc == &g_adc_handle && starts == stops + 1);
    ++stops;
    return (frame == 5 && ch == first_channel) ? HAL_ERROR : HAL_OK;
}

#define HAL_Init() ((void)0)
#define sys_stm32_clock_init(n,m,p,q) assert(n==336 && m==8 && p==2 && q==7)
#define delay_init(n) assert(n==168)
#define usart_init(n) assert(n==115200)
#define led_init() ((void)0)
#define lcd_init() ((void)0)
#define lcd_display_dir(n) assert(n==1)
#define adc_init() ((void)0)
#define LED0_TOGGLE() ((void)0)
#define lcd_clear(color) ((void)(color))
static void HAL_GPIO_Init(int port, GPIO_InitTypeDef *g)
{
    assert(port == GPIOA && g->Pin == GPIO_PIN_4 && g->Mode == GPIO_MODE_ANALOG && !g->Pull);
}

static struct { uint16_t width, height; } lcddev;
static uint16_t g_back_color;
static unsigned off_label, single_label;
static void lcd_fill(unsigned x, unsigned y, unsigned x1, unsigned y1, uint32_t color)
{
    (void)color;
    assert(x <= x1 && x1 < lcddev.width && y <= y1 && y1 < lcddev.height);
}
static void lcd_color_fill(unsigned x, unsigned y, unsigned x1, unsigned y1, uint16_t *pixels)
{
    assert(pixels && (x1-x+1)*(y1-y+1) <= 2048);
    lcd_fill(x, y, x1, y1, 0);
}
static void lcd_show_string(unsigned x, unsigned y, unsigned w, unsigned h,
                            unsigned size, char *s, uint16_t color)
{
    lcd_fill(x, y, x+w-1, y+h-1, color);
#if PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE
    if (!strcmp(s, "RETEST") || !strcmp(s, "NORMAL") || !strcmp(s, "SUSPECT_OPEN"))
    {
        assert((size == 16 || size == 24 || size == 32) && h >= size && strlen(s)*size/2 <= w);
        assert(y+h <= lcddev.height/6U + 8U);
        fprintf(stderr, "BADGE %u %s\n", frame, s);
        return;
    }
#endif
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
    assert((size == 16 || size == 32) && h >= size && strlen(s)*size/2 <= w);
    fprintf(stderr, "OHM %u %u %s\n", frame, y, s);
    return;
#endif
    assert(size == 16 && strlen(s)*8 <= w);
    if (!strcmp(s, "OFF")) ++off_label;
    if (!strcmp(s, RED_ACTIVE ? "PA5 ONLY" : "PA4 ONLY")) ++single_label;
}

#include "adc_ui.c"
static void delay_ms(unsigned ms)
{
    assert(ms == 100 && starts == stops && configured == RED_ACTIVE + BLACK_ACTIVE);
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
    assert(configured == 2);
    starts = stops = configured = 0;
    if (++frame > 38U) exit(0);
#else
    assert(panel.ready && off_label == !(RED_ACTIVE && BLACK_ACTIVE) && off_label == single_label);
    if (frame == 1 || (frame >= 7 && frame != 13 && frame != 20))
    {
        assert(starts == configured * (PROBE_SAMPLES + 1));
        int negative = frame == 1 || frame == 9 || (frame >= 17 && frame <= 23);
        assert(panel.sign_state == (RED_ACTIVE && BLACK_ACTIVE && negative));
        assert((panel.last_mv[0] != UINT16_MAX) == RED_ACTIVE);
        assert((panel.last_mv[1] != UINT16_MAX) == BLACK_ACTIVE);
    }
    else
    {
        assert(panel.sign_state == ((frame == 2 || frame == 13) ? 3 : 2));
        assert(panel.last_mv[0] == UINT16_MAX && panel.last_mv[1] == UINT16_MAX);
    }
    starts = stops = configured = 0;
    if (++frame > (PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE ? 27U : 9U)) exit(0);
#endif
}

#define main firmware_main
#include "main.c"
#undef main
int main(int argc, char **argv)
{
    assert(argc == 3);
    lcddev.width = (uint16_t)atoi(argv[1]);
    lcddev.height = (uint16_t)atoi(argv[2]);
    fprintf(stderr, "SYNTHETIC HAL TEST ONLY: not a hardware record.\n");
    (void)HAL_GetTick();
    return firmware_main();
}

/**
 ****************************************************************************************************
 * @file        main.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.0
 * @date        2021-10-18
 * @brief       单通道ADC采集 实验
 * @license     Copyright (c) 2020-2032, 广州市星翼电子科技有限公司
 ****************************************************************************************************
 * @attention
 *
 * 实验平台:正点原子 探索者 F407开发板
 * 在线视频:www.yuanzige.com
 * 技术论坛:www.openedv.com
 * 公司网址:www.alientek.com
 * 购买地址:openedv.taobao.com
 *
 ****************************************************************************************************
 */

#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LED/led.h"
#include "./BSP/LCD/lcd.h"
#include "./BSP/ADC/adc.h"
#include "adc_ui.h"
#include "probe_config.h"
#include <stdio.h>
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
#include "resistance_ui.h"
#endif


extern ADC_HandleTypeDef g_adc_handle;

#if PROBE_DIAG_MODE
typedef struct
{
    uint16_t raw;
    /* codes[0] is the existing discarded conversion, never averaged. */
    uint16_t codes[PROBE_SAMPLES + 1U];
} ProbeReading;
#else
typedef uint16_t ProbeReading;
#endif

static uint16_t millivolts(uint16_t raw)
{
    return (uint16_t)((uint32_t)raw * PROBE_VREF_MV / 4096U);
}

static HAL_StatusTypeDef read_probe(uint32_t channel, ProbeReading *reading)
{
    ADC_ChannelConfTypeDef config = {0};
    uint32_t sum = 0;
    config.Channel = channel;
    config.Rank = 1;
    config.SamplingTime = ADC_SAMPLETIME_480CYCLES;
    if (HAL_ADC_ConfigChannel(&g_adc_handle, &config) != HAL_OK)
        return HAL_ERROR;

    for (unsigned int i = 0; i <= PROBE_SAMPLES; ++i)
    {
        HAL_StatusTypeDef result = HAL_ADC_Start(&g_adc_handle);
        uint32_t code = 0;
        if (result == HAL_OK)
        {
            result = HAL_ADC_PollForConversion(&g_adc_handle, 10);
            if (result == HAL_OK)
                code = HAL_ADC_GetValue(&g_adc_handle);
        }
        HAL_StatusTypeDef stop_status = HAL_ADC_Stop(&g_adc_handle);
        if (result == HAL_TIMEOUT)
            return HAL_TIMEOUT;
        if (stop_status != HAL_OK || result != HAL_OK || code > 4095)
            return HAL_ERROR;
#if PROBE_DIAG_MODE
        reading->codes[i] = (uint16_t)code;
#endif
        if (i != 0)
            sum += code;
    }
    const uint16_t average = (uint16_t)(sum / PROBE_SAMPLES);
#if PROBE_DIAG_MODE
    reading->raw = average;
#else
    *reading = average;
#endif
    return HAL_OK;
}

#if PROBE_DIAG_MODE
static const char *adc_status_name(HAL_StatusTypeDef status)
{
    if (status == HAL_OK)
        return "OK";
    return status == HAL_TIMEOUT ? "TIMEOUT" : "ERROR";
}

/* Called only after both bursts finish: no UART work between conversions. */
static void print_capture(const ProbeReading *reading)
{
    if (!reading)
    {
        printf(",,,,");
        return;
    }
    uint16_t minimum = reading->codes[1], maximum = minimum;
    for (unsigned int i = 2; i <= PROBE_SAMPLES; ++i)
    {
        if (reading->codes[i] < minimum)
            minimum = reading->codes[i];
        if (reading->codes[i] > maximum)
            maximum = reading->codes[i];
    }
    printf(",%u,%u,%u,", (unsigned int)reading->codes[0],
           (unsigned int)minimum, (unsigned int)maximum);
    for (unsigned int i = 1; i <= PROBE_SAMPLES; ++i)
        printf("%s%u", i == 1 ? "" : ";", (unsigned int)reading->codes[i]);
}

#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE && !defined(PROBE_OHM_SIMPLE)
static uint16_t retained_span(const ProbeReading *reading)
{
    uint16_t low = reading->codes[1], high = low;
    for (unsigned int i = 2; i <= PROBE_SAMPLES; ++i)
    {
        if (reading->codes[i] < low) low = reading->codes[i];
        if (reading->codes[i] > high) high = reading->codes[i];
    }
    return (uint16_t)(high - low);
}
#endif

static void diagnostic_frame(uint32_t sequence)
{
    ProbeReading red, black;
    const uint8_t use_red = PROBE_DIAG_MODE != PROBE_DIAG_PA4_ONLY;
    const uint8_t use_black = PROBE_DIAG_MODE != PROBE_DIAG_PA5_ONLY;
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
#ifdef PROBE_OHM_SIMPLE
    const char *mode = "RESISTANCE_SIMPLE";
#else
    const char *mode = "RESISTANCE";
#endif
#else
    const char *mode = use_red && use_black ? "DUAL" : (use_red ? "PA5_ONLY" : "PA4_ONLY");
#endif
    const uint32_t tick_ms = HAL_GetTick();
    HAL_StatusTypeDef red_status = use_red ? read_probe(ADC_CHANNEL_5, &red) : HAL_OK;
    HAL_StatusTypeDef black_status = use_black ? read_probe(ADC_CHANNEL_4, &black) : HAL_OK;
    HAL_StatusTypeDef status = HAL_OK;
    if (red_status == HAL_TIMEOUT || black_status == HAL_TIMEOUT)
        status = HAL_TIMEOUT;
    else if (red_status != HAL_OK || black_status != HAL_OK)
        status = HAL_ERROR;

    /* Reject a partial frame, even when the other channel succeeded. */
    const uint8_t have_red = use_red && status == HAL_OK;
    const uint8_t have_black = use_black && status == HAL_OK;
    const uint16_t red_mv = have_red ? millivolts(red.raw) : 0;
    const uint16_t black_mv = have_black ? millivolts(black.raw) : 0;
    const int32_t delta = (int32_t)red_mv - black_mv;
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
#ifdef PROBE_OHM_SIMPLE
    static OhmSimple filter;
    const OhmResult result = ohm_simple_update(&filter, have_black && have_red,
                                                black.codes + 1, red.codes + 1, PROBE_SAMPLES);
#else
    static OhmFilter filter;
    const OhmResult result = ohm_update(&filter, have_black && have_red,
                                        have_black ? black.raw : 0, have_red ? red.raw : 0,
                                        have_black ? retained_span(&black) : 0,
                                        have_red ? retained_span(&red) : 0);
#endif
#else
    const int32_t display_mv = use_red && use_black ? delta : (use_red ? red_mv : black_mv);
#endif
    printf("%lu,", (unsigned long)sequence);
    if (have_black)
        printf("%u", (unsigned int)black.raw);
    putchar(',');
    if (have_red)
        printf("%u", (unsigned int)red.raw);
    putchar(',');
    if (have_black)
        printf("%u", (unsigned int)black_mv);
    putchar(',');
    if (have_red)
        printf("%u", (unsigned int)red_mv);
    putchar(',');
    if (have_red && have_black)
        printf("%+ld", (long)delta);
    printf(",%u,%u,%s,UNCONFIRMED,REAL_ADC,%lu,%s",
           (unsigned int)PROBE_VREF_MV, (unsigned int)PROBE_SAMPLES,
           adc_status_name(status), (unsigned long)tick_ms, mode);
    print_capture(have_black ? &black : NULL);
    print_capture(have_red ? &red : NULL);
#if PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE
    static FixtureFilter filter;
    const FixtureState state = fixture_update(&filter, have_red && have_black, red_mv, black_mv);
    printf(",%s,%s,%s\r\n", adc_status_name(black_status), adc_status_name(red_status),
           fixture_name(state));
#elif PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
    printf(",%s,%s,%u,", adc_status_name(black_status), adc_status_name(red_status),
           (unsigned int)PROBE_RREF_OHM);
    if (ohm_has_value(result))
        printf("%lu", (unsigned long)result.ohm);
    printf(",%s\r\n", ohm_name(result.state));
#else
    printf(",%s,%s\r\n", use_black ? adc_status_name(black_status) : "SKIPPED",
           use_red ? adc_status_name(red_status) : "SKIPPED");
#endif
    fflush(stdout);

#if PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE
    adc_ui_fixture(state);
#endif
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
    ohm_ui_show(result, status == HAL_OK, black_mv, red_mv);
#else
    if (status != HAL_OK)
        adc_ui_invalid(status == HAL_TIMEOUT);
    else
        adc_ui_show(red_mv, black_mv, display_mv);
#endif
}
#endif

int main(void)
{
    GPIO_InitTypeDef input = {0};
#if !PROBE_DIAG_MODE
    ProbeReading red, black;
#endif

    HAL_Init();
    sys_stm32_clock_init(336, 8, 2, 7);
    delay_init(168);
    usart_init(115200);
    led_init();
    lcd_init();
    lcd_display_dir(1);
    adc_init();
    input.Pin = GPIO_PIN_4;
    input.Mode = GPIO_MODE_ANALOG;
    input.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &input);
#if PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
    ohm_ui_init();
#else
    adc_ui_init();
#endif
    uint32_t sequence = 0;
#if PROBE_DIAG_MODE
    printf("seq,pa4_raw,pa5_raw,pa4_mv,pa5_mv,delta_mv,vref_mv,samples,adc_status,connection,source,"
           "tick_ms,mode,pa4_discard,pa4_min,pa4_max,pa4_codes,pa5_discard,pa5_min,pa5_max,pa5_codes,"
           "pa4_status,pa5_status"
#if PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE
           ",fixture_state"
#elif PROBE_DIAG_MODE == PROBE_DIAG_RESISTANCE
           ",rref_ohm,rx_ohm,ohm_state"
#endif
           "\r\n");
    fflush(stdout);
#elif PROBE_CSV
    puts("seq,pa4_raw,pa5_raw,pa4_mv,pa5_mv,delta_mv,vref_mv,samples,adc_status,connection,source");
#endif

    for (;;)
    {
        ++sequence;
#if PROBE_DIAG_MODE
        diagnostic_frame(sequence);
#else
        HAL_StatusTypeDef red_status = read_probe(ADC_CHANNEL_5, &red);
        HAL_StatusTypeDef black_status = read_probe(ADC_CHANNEL_4, &black);
        if (red_status == HAL_OK && black_status == HAL_OK)
        {
            uint16_t red_mv = millivolts(red);
            uint16_t black_mv = millivolts(black);
            int32_t delta = (int32_t)red_mv - black_mv;
#if PROBE_CSV
            printf("%lu,%u,%u,%u,%u,%+ld,%u,%u,OK,UNCONFIRMED,REAL_ADC\r\n",
                   (unsigned long)sequence, (unsigned int)black, (unsigned int)red,
                   (unsigned int)black_mv, (unsigned int)red_mv, (long)delta,
                   PROBE_VREF_MV, PROBE_SAMPLES);
#else
            printf("PA5 raw=%u mv=%u | PA4 raw=%u mv=%u | delta_mv=%+ld"
                   " | seq=%lu vref_mv=%u n=%u adc=OK connection=UNCONFIRMED source=REAL_ADC\r\n",
                   (unsigned int)red, (unsigned int)red_mv,
                   (unsigned int)black, (unsigned int)black_mv, (long)delta,
                   (unsigned long)sequence, PROBE_VREF_MV, PROBE_SAMPLES);
#endif
            adc_ui_show(red_mv, black_mv, delta);
        }
        else
        {
            uint8_t timeout = red_status == HAL_TIMEOUT || black_status == HAL_TIMEOUT;
            const char *status = timeout ? "TIMEOUT" : "ERROR";
#if PROBE_CSV
            printf("%lu,,,,,,%u,%u,%s,UNCONFIRMED,REAL_ADC\r\n",
                   (unsigned long)sequence, PROBE_VREF_MV, PROBE_SAMPLES, status);
#else
            printf("Dual probe: INVALID ADC | seq=%lu vref_mv=%u n=%u adc=%s"
                   " connection=UNCONFIRMED source=REAL_ADC\r\n",
                   (unsigned long)sequence, PROBE_VREF_MV, PROBE_SAMPLES, status);
#endif
            adc_ui_invalid(timeout);
        }
#endif
        LED0_TOGGLE();
        delay_ms(100);
    }
}

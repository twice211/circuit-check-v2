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


extern ADC_HandleTypeDef g_adc_handle;

static HAL_StatusTypeDef read_probe(uint32_t channel, uint16_t *raw)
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
        if (i != 0)
            sum += code;
    }
    *raw = (uint16_t)(sum / PROBE_SAMPLES);
    return HAL_OK;
}

int main(void)
{
    GPIO_InitTypeDef input = {0};
    uint16_t red, black;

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
    adc_ui_init();
    uint32_t sequence = 0;
#if PROBE_CSV
    puts("seq,pa4_raw,pa5_raw,pa4_mv,pa5_mv,delta_mv,vref_mv,samples,adc_status,connection,source");
#endif

    for (;;)
    {
        ++sequence;
        HAL_StatusTypeDef red_status = read_probe(ADC_CHANNEL_5, &red);
        HAL_StatusTypeDef black_status = read_probe(ADC_CHANNEL_4, &black);
        if (red_status == HAL_OK && black_status == HAL_OK)
        {
            uint16_t red_mv = (uint16_t)((uint32_t)red * PROBE_VREF_MV / 4096U);
            uint16_t black_mv = (uint16_t)((uint32_t)black * PROBE_VREF_MV / 4096U);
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
        LED0_TOGGLE();
        delay_ms(100);
    }
}

/* Separate ARM GCC image: no ADC, touch, modem or board pin probing at boot. */
#include "SYSTEM/sys/sys.h"
#include "SYSTEM/usart/usart.h"
#include "SYSTEM/delay/delay.h"
#include "BSP/LCD/lcd.h"
#include "ina226.h"
#include <stdio.h>

static const InaConfig cfg = {
    INA_SHUNT_UOHM, INA_LIMIT_MA, INA_ADDRESS, INA_POLARITY_CHECKED,
    INA_ID_ONLY_BUILD, INA_NOMINAL_R100
};

/* DS8626 table 9: both pairs use I2C1 AF4. Never sample or drive the
 * other pair as a fallback. This is a compile-time wiring choice. */
#ifndef INA_USE_PB67
#define INA_USE_PB67 0
#endif
#if INA_USE_PB67 == 1
#define LINES (GPIO_PIN_6 | GPIO_PIN_7)
#define PIN_LABEL "PB6:SCL PB7:SDA"
#elif INA_USE_PB67 == 0
#define LINES (GPIO_PIN_8 | GPIO_PIN_9)
#define PIN_LABEL "PB8:SCL PB9:SDA"
#else
#error Expected INA_USE_PB67 0 or 1
#endif

static I2C_HandleTypeDef i2c;

static void release_lines(void)
{
    /* Do not toggle SCL/SDA to force bus recovery. */
    GPIO_InitTypeDef pins = {0};
    pins.Pin = LINES;
    pins.Mode = GPIO_MODE_INPUT;
    pins.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOB, &pins);
}

static InaStatus start_bus(void)
{
    /* Arm only after deliberate KEY0 release-press-hold-release sequence.
     * Digital reads cannot check for a 5 V pull-up or an actively driven pin. */
    for (unsigned i = 0; i < 10; ++i) {
        if ((GPIOB->IDR & LINES) != LINES) return INA_LINE_LOW;
        delay_ms(1);
    }
    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_I2C1_FORCE_RESET();
    __HAL_RCC_I2C1_RELEASE_RESET();
    GPIO_InitTypeDef pins = {0};
    pins.Pin = LINES;
    pins.Mode = GPIO_MODE_AF_OD;
    pins.Pull = GPIO_NOPULL;
    pins.Speed = GPIO_SPEED_FREQ_HIGH;
    pins.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &pins);
    i2c = (I2C_HandleTypeDef){0};
    i2c.Instance = I2C1;
    /* ES0182 2.10.4: avoid the repeated-START window at 88..100 kHz.
     * APB1 = 42 MHz, standard-mode CCR = 250, nominal SCL = 84 kHz. */
    i2c.Init.ClockSpeed = 84000;
    i2c.Init.DutyCycle = I2C_DUTYCYCLE_2;
    i2c.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    i2c.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    i2c.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    i2c.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    return HAL_I2C_Init(&i2c) == HAL_OK ? INA_RAW : INA_INIT;
}

static InaStatus read_word(uint8_t addr, uint8_t reg, uint16_t *word)
{
    uint8_t bytes[2];
    HAL_StatusTypeDef result = HAL_I2C_Mem_Read(&i2c, (uint16_t)addr << 1,
        reg, I2C_MEMADD_SIZE_8BIT, bytes, 2, 10);
    if (result == HAL_OK) {
        *word = ((uint16_t)bytes[0] << 8) | bytes[1];
        return INA_RAW;
    }
    if (result == HAL_BUSY) return INA_BUSY;
    uint32_t err = HAL_I2C_GetError(&i2c);
    if (result == HAL_TIMEOUT || (err & HAL_I2C_ERROR_TIMEOUT)) return INA_TIMEOUT;
    return (err & HAL_I2C_ERROR_AF) ? INA_NACK : INA_IO;
}

static void row(unsigned n, const char *text, uint16_t color)
{
    /* Fixed-width opaque lines remove old numbers on a short/error frame. */
    char padded[37];
    snprintf(padded, sizeof(padded), "%-36.36s", text);
    if (lcddev.width >= 304 && lcddev.height >= 208)
        lcd_show_string(8, 8 + n * 24, 288, 16, 16, padded, color);
}

static void show(InaStatus status, const InaFrame *f)
{
    char buf[40];
    const int valid = ina_valid(status);
    snprintf(buf, sizeof(buf), "%s 0x%02X   " PIN_LABEL,
             cfg.id_only ? "ID ONLY" : (cfg.nominal_r100 ? "R100" : "INA226"),
             (unsigned)cfg.address);
    row(0, buf, BLACK);
    row(1, ina_name(status), valid || status == INA_ID_ONLY ? BLUE : RED);
    if (status == INA_ID_ONLY) {
        snprintf(buf, sizeof(buf), "TI=%04X   DIE=%04X", (unsigned)f->manufacturer, (unsigned)f->die);
        row(2, buf, BLACK);
        row(3, "CFG=4127  CAL=0000", BLACK);
        row(4, "No voltage/current sampled", BLACK);
        row(5, "I2C released", BLACK);
        row(6, "Power off before rewiring", BLUE);
        row(7, "ID ONLY  /  repeat: hold KEY0", BLACK);
        return;
    }
    if (valid) {
        snprintf(buf, sizeof(buf), "Bus     %ld.%02ld mV", (long)f->bus_uv / 1000,
                 (long)f->bus_uv % 1000 / 10);
        row(2, buf, BLACK);
        long mag = f->shunt_nv < 0 ? -f->shunt_nv : f->shunt_nv;
        snprintf(buf, sizeof(buf), "Shunt   %s%ld.%ld uV", f->shunt_nv < 0 ? "-" : "",
                 mag / 1000, mag % 1000 / 100);
        row(3, buf, BLACK);
    } else {
        row(2, "Bus     --", BLACK);
        row(3, "Shunt   --", BLACK);
    }
    if (ina_estimate(status)) {
        snprintf(buf, sizeof(buf), "I est   %ld uA", (long)f->current_ua);
        row(4, buf, BLACK);
        snprintf(buf, sizeof(buf), "P est   %ld uW", (long)f->power_uw);
        row(5, buf, BLACK);
    } else {
        row(4, "I       --", BLACK);
        row(5, "P       --", BLACK);
    }
    if (valid && f->alarm)
        snprintf(buf, sizeof(buf), "LIMIT   bits=%u", (unsigned)f->alarm);
    else if (valid)
        snprintf(buf, sizeof(buf), "%s", cfg.limit_ma ? "Software alarm only" : "No current limit alarm");
    else
        snprintf(buf, sizeof(buf), "Check pins + 3V3 pull-ups first");
    row(6, buf, (!valid || f->alarm) ? RED : BLUE);
    if (!valid) row(7, "Hold KEY0 1.2s after checks; let go", BLACK);
    else if (cfg.polarity_checked) row(7, ina_direction(&cfg, status, f), BLACK);
    else row(7, cfg.nominal_r100 ? "Nominal R100 / not calibrated" :
            (cfg.shunt_uohm ? "Ohm estimate / check polarity" : "No shunt R / voltages only"), BLACK);
}

static void await_arm(void)
{
    /* Boot-held or stuck keys cannot arm. Do not enable on contact bounce. */
    unsigned released = 0, pressed = 0, done = 0;
    while (done < 4) {
        const int high = HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_4) == GPIO_PIN_SET;
        if (released < 4) released = high ? released + 1 : 0;
        else if (pressed < 21) pressed = high ? 0 : pressed + 1;
        else done = high ? done + 1 : 0;
        delay_ms(50);
    }
}

int main(void)
{
    HAL_Init();
    sys_stm32_clock_init(336, 8, 2, 7);
    delay_init(168);
    usart_init(115200);
    lcd_init();
    lcd_display_dir(1);
    lcd_clear(WHITE);
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    release_lines();
    GPIO_InitTypeDef key = {0};
    key.Pin = GPIO_PIN_4;
    key.Mode = GPIO_MODE_INPUT;
    key.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOE, &key);
    uint32_t seq = 0;
    InaFrame frame = {0};
    ina_csv_header();
    ina_csv_row(seq, HAL_GetTick(), &cfg, INA_LOCKED, &frame);
    show(INA_LOCKED, &frame);
    for (;;) {
        await_arm();
        InaStatus status = start_bus();
        frame = (InaFrame){0};
        for (;;) {
            uint32_t tick = HAL_GetTick();
            if (ina_valid(status))
                status = ina_sample(&cfg, read_word, &frame);
            const int valid = ina_valid(status);
            if (!valid) {
                release_lines();
                __HAL_RCC_I2C1_CLK_DISABLE();
            }
            ina_csv_row(++seq, tick, &cfg, status, &frame);
            show(status, &frame);
            if (!valid) break;
            delay_ms(200);
        }
    }
}

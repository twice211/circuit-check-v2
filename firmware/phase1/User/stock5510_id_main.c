/* A single explicitly armed ID probe. This is not the touch demo. */
#if PROBE_DIAG_MODE != 11 || !defined(CC_STOCK5510_ID_ONLY)
#error Explicit stock 5510 ID-only diagnostic profile required
#endif
#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LCD/lcd.h"
#include <stdio.h>
#include <string.h>
#include "stock5510_id_gate.h"
static void io_scl(int high) { HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static void io_sda(int high) { HAL_GPIO_WritePin(GPIOF, GPIO_PIN_11, high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static int read_scl(void) { return !!(GPIOB->IDR & GPIO_PIN_0); }
static int read_sda(void) { return !!(GPIOF->IDR & GPIO_PIN_11); }
static void pause_half(void) { delay_us(6); }
#include "stock5510_id_wire.h"
enum { BG = 0x08a4, FG = 0xffff, PASS = 0x4757, WARN = 0xfde7 };
static void bus_mode(uint32_t mode)
{
    GPIO_InitTypeDef pin = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    io_sda(1); io_scl(1);
    pin.Mode = mode;
    pin.Pull = GPIO_NOPULL;
    pin.Speed = GPIO_SPEED_FREQ_LOW;
    pin.Pin = GPIO_PIN_0; HAL_GPIO_Init(GPIOB, &pin);
    pin.Pin = GPIO_PIN_11; HAL_GPIO_Init(GPIOF, &pin);
}
static void line(int y, const char *s, unsigned color)
{
    int x = 400 - (int)strlen(s) * 6;
    for (; *s && x + 12 <= 800; ++s, x += 12)
        lcd_show_char(x, y, *s, 24, 1, color);
}
static void halt(void) { for (;;) __WFI(); }
static unsigned keys(void)
{
    uint32_t k = ~GPIOE->IDR;
    return (k & GPIO_PIN_4 ? 1U : 0U) | (k & GPIO_PIN_3 ? 2U : 0U) | (k & GPIO_PIN_2 ? 4U : 0U);
}
static void display_id(int y, const char *label, const uint8_t id[4], unsigned color)
{
    char out[64], ascii[5] = {0};
    for (int i=0; i<4; ++i) ascii[i] = 32 <= id[i] && id[i] < 127 ? (char)id[i] : '.';
    snprintf(out, sizeof out, "%s %02X %02X %02X %02X / %s", label,
             (unsigned)id[0], (unsigned)id[1], (unsigned)id[2], (unsigned)id[3], ascii);
    line(y, out, color); printf("%s\r\n", out);
}
int main(void)
{
    HAL_Init(); sys_stm32_clock_init(336,8,2,7);
    delay_init(168); usart_init(115200);
    lcd_init(); lcd_display_dir(1);
    printf("TOUCH ID LOCKED LCD=%04X %ux%u\r\n",
           (unsigned)lcddev.id, (unsigned)lcddev.width, (unsigned)lcddev.height);
    fflush(stdout);
    if (!panel_ok(lcddev.id, lcddev.width, lcddev.height)) {
        printf("LCD MISMATCH / TOUCH BUS UNTOUCHED\r\n"); fflush(stdout);
        halt();
    }
    __HAL_RCC_GPIOE_CLK_ENABLE();
    GPIO_InitTypeDef key = {0};
    key.Pin = GPIO_PIN_4 | GPIO_PIN_3 | GPIO_PIN_2;
    key.Mode = GPIO_MODE_INPUT; key.Pull = GPIO_PULLUP; HAL_GPIO_Init(GPIOE,&key);
    lcd_clear(BG);
    line(48,"CircuitCheck / TOUCH ID ONLY",FG);
    line(107,"LCD 5510 / 800 x 480",PASS);
    line(176,"REMOVE EXTERNAL WIRING",WARN);
    line(238,"HOLD KEY0 1.2s THEN RELEASE",FG);
    line(306,"ONE PROBE / NO PANEL RESET",FG);
    Gate g = {0};
    while (!gate_step(&g,HAL_GetTick(),keys())) delay_ms(5);

    lcd_clear(BG);
    line(50,"TOUCH ID / I2C " STOCK5510_ADDRESS_TEXT,FG);
    bus_mode(GPIO_MODE_INPUT);
    for (int i=0; i<8; ++i) {
        delay_ms(1);
        if (!read_scl() || !read_sda()) {
            line(172,"BUS NOT IDLE / NO PROBE",WARN);
            line(350,"STOPPED / TOUCH PINS RELEASED",FG);
            printf("BUS NOT IDLE / TOUCH PINS INPUT\r\n"); fflush(stdout);
            halt();
        }
    }
    bus_mode(GPIO_MODE_OUTPUT_OD);
    uint8_t first[4] = {0}, second[4] = {0};
    enum IdResult result = read_id_pair(first, second);
    bus_mode(GPIO_MODE_INPUT);

    const char *label = result == ID_OK ? "ID READ TWICE / MATCH" :
                        result == ID_NO_ACK ? "NO ACK / STOPPED" :
                        result == ID_MISMATCH ? "ID READ TWICE / MISMATCH" :
                        "I2C ERROR / STOPPED";
    line(137,label,result == ID_OK ? PASS : WARN);
    printf("%s\r\n",label);
    if (result == ID_OK || result == ID_MISMATCH) {
        display_id(202,"READ 1:",first,FG);
        display_id(252,"READ 2:",second,FG);
    }
    line(353,"STOPPED / TOUCH PINS RELEASED",FG);
    line(402,"RESET TO RETRY",FG);
    printf("TOUCH PINS INPUT / RESET TO RETRY\r\n"); fflush(stdout);
    halt();
}

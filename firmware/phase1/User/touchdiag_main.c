/* Standalone engineering check, never linked into a measurement build. */
#if PROBE_DIAG_MODE != 10 || !defined(CC_EXPLORER34_MD0430_CT)
#error Explicit Explorer V3.4 with MD0430 V1.7 capacitive profile required
#endif
#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LCD/lcd.h"
#include <stdio.h>
#include <string.h>
static void io_scl(int high) { HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0, high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static void io_sda(int high) { HAL_GPIO_WritePin(GPIOF, GPIO_PIN_11, high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static int read_scl(void) { return !!(GPIOB->IDR & GPIO_PIN_0); }
static int read_sda(void) { return !!(GPIOF->IDR & GPIO_PIN_11); }
static void pause_half(void) { delay_us(6); }
#include "touch_wire.h"
enum { BG = 0x08a4, FG = 0xffff, DIM = 0x3150, HIT_COLOR = 0x4757, WARN = 0xfde7 };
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
static void text(int x, int y, const char *s, unsigned color)
{
    for (; *s && x + 12 <= 800; ++s, x += 12) lcd_show_char(x, y, *s, 24, 1, color);
}
static void line(int y, const char *s, unsigned color)
{
    lcd_fill(132, y, 667, y+23, BG);
    text(400 - (int)strlen(s) * 6, y, s, color);
}
static void stop(const char *why)
{
    bus_mode(GPIO_MODE_INPUT);
    line(310, why, WARN);
    line(353, "STOPPED / RESET TO RETRY", FG);
    printf("TOUCH STOP %s\r\n", why); fflush(stdout);
    for (;;) __WFI();
}
static void targets(unsigned flags, unsigned active)
{
    for (unsigned k = 0; k < 5; ++k) {
        int x = target_xy[k][0], y = target_xy[k][1];
        unsigned hit = flags & (1U << k);
        unsigned color = active == k+1 ? WARN : hit ? HIT_COLOR : DIM;
        lcd_fill(x-46, y-36, x+46, y+36, color);
        char label[] = {'1' + (char)k, 0};
        text(x-6, y-12, label, color == DIM ? FG : BG);
    }
}
static unsigned keys(void)
{
    uint32_t k = ~GPIOE->IDR;
    return (k & GPIO_PIN_4 ? 1U : 0U) | (k & GPIO_PIN_3 ? 2U : 0U) | (k & GPIO_PIN_2 ? 4U : 0U);
}
int main(void)
{
    HAL_Init(); sys_stm32_clock_init(336,8,2,7);
    delay_init(168); usart_init(115200);
    lcd_init(); lcd_display_dir(1);
    printf("TOUCH LOCKED LCD=%04X %ux%u / E34-MD0430-CT\r\n",
           (unsigned)lcddev.id, (unsigned)lcddev.width, (unsigned)lcddev.height);
    fflush(stdout);
    if (!panel_ok(lcddev.id, lcddev.width, lcddev.height)) {
        printf("TOUCH UNSUPPORTED LCD; BUS OFF\r\n"); fflush(stdout);
        for (;;) __WFI();
    }
    __HAL_RCC_GPIOE_CLK_ENABLE();
    GPIO_InitTypeDef key = {0};
    key.Pin = GPIO_PIN_4 | GPIO_PIN_3 | GPIO_PIN_2;
    key.Mode = GPIO_MODE_INPUT; key.Pull = GPIO_PULLUP; HAL_GPIO_Init(GPIOE,&key);
    lcd_clear(BG);
    line(30, "CircuitCheck  /  TOUCH ONLY", FG);
    char out[64];
    snprintf(out, sizeof out, "LCD %04X    800 x 480", (unsigned)lcddev.id);
    line(80,out,HIT_COLOR);
    line(140,"LOCKED: VERIFY EXPLORER V3.4",WARN);
    line(184,"MD0430 V1.7 CAPACITIVE ONLY",WARN);
    line(228,"REMOVE EXTERNAL WIRING FIRST",FG);
    line(275,"IF VERIFIED: HOLD K0 1.2s / RELEASE",FG);
    line(340,"UNKNOWN? STOP. NO PROBE.",WARN);
    Gate g = {0};
    while (!gate_step(&g,HAL_GetTick(),keys())) delay_ms(5);

    lcd_clear(BG);
    bus_mode(GPIO_MODE_INPUT);
    for (int i=0; i<8; ++i) {
        delay_ms(1);
        if (!read_scl() || !read_sda()) stop("BUS LOW");
    }
    bus_mode(GPIO_MODE_OUTPUT_OD);
    Device d;
    enum Bus result = identify(&d);
    printf("TOUCH ADDR=0x%02X ID_HEX=%02X%02X%02X%02X\r\n",
           (unsigned)d.addr, (unsigned)d.id[0], (unsigned)d.id[1],
           (unsigned)d.id[2], (unsigned)d.id[3]); fflush(stdout);
    if (result != BUS_OK) stop(result == BUS_UNKNOWN_ID ? "UNSUPPORTED ID" :
                               result == BUS_NO_DEVICE ? "NO ACK" : "BUS / ID ERROR");
    snprintf(out,sizeof out,"TOUCH  ID %.4s   ADDR 0x%02X",(char *)d.id,(unsigned)d.addr);
    line(32,out,FG);
    line(80,"TAP 1..5 / HOLD 5 / K2 STOPS",FG);
    line(158,"WAITING FOR TOUCH",WARN);
    line(396,"ADC / MODEM / INA OFF",FG);
    Finger f = {0};
    targets(0,0);
    static const char *const name[] = {"NONE","DOWN","MOVE","HOLD","TAP+UP","UP","CANCEL","STALE"};
    for (;;) {
        if (keys() & 4U) stop("STOP BY K2");
        uint8_t status;
        unsigned rx,ry;
        result = sample(&d,&status,&rx,&ry);
        if (result != BUS_OK) stop(result == BUS_BAD_FRAME ? "BAD REPORT" : "I2C ERROR");
        uint32_t now = HAL_GetTick();
        unsigned e = finger_sample(&f,now,status & 128,status & 15,rx,ry);
        if (e != T_NONE) {
            if (e == T_CANCEL || e == T_LOST) snprintf(out,sizeof out,"%s / RELEASE",name[e]);
            else snprintf(out,sizeof out,"%s   X=%u  Y=%u",name[e],(unsigned)f.x,(unsigned)f.y);
            line(158,out,e == T_TAP ? HIT_COLOR : WARN);
            if (e != T_MOVE) targets(f.seen,f.down ? f.target : 0);
            line(314, f.seen == 31 ? "5 TARGETS HIT / CHECK ORIENTATION" : "GREEN = TAP ON RELEASE", FG);
            printf("TOUCH %lu %s n=%u rx=%u ry=%u target=%u mask=%02X\r\n",
                   (unsigned long)now,out,status & 15U,rx,ry,(unsigned)f.target,(unsigned)f.seen);
            fflush(stdout);
        }
        delay_ms(8);
    }
}

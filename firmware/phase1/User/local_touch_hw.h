#ifndef CC_LOCAL_TOUCH_HW_H
#define CC_LOCAL_TOUCH_HW_H

#include "local_tap.h"

/* Same lines as the separately validated fixed-address GT911 drawing test.
 * Neither PB1/INT nor PC13/RESET is touched. No power sequencing. */
static void io_scl(int high)
{
    HAL_GPIO_WritePin(GPIOB,GPIO_PIN_0,high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
static void io_sda(int high)
{
    HAL_GPIO_WritePin(GPIOF,GPIO_PIN_11,high ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
static int read_scl(void) { return !!(GPIOB->IDR & GPIO_PIN_0); }
static int read_sda(void) { return !!(GPIOF->IDR & GPIO_PIN_11); }
static void pause_half(void) { delay_us(6); }

/* Per-clock stretch bound stays in the proven driver; also bound the
 * combined status/coordinates/clear or double-ID transaction window. */
static uint32_t local_i2c_start;
#define CC_GT911_IN_TIME() (HAL_GetTick() - local_i2c_start < 7U)
#include "stock5510_gt911_wire.h"
#undef CC_GT911_IN_TIME

static uint8_t local_touch_online;
static GT911 local_gt;
static LocalTap local_tap;
static uint32_t local_touch_last;

static void local_bus_mode(uint32_t mode)
{
    GPIO_InitTypeDef p={0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    io_sda(1);
    io_scl(1);
    p.Mode=mode;
    p.Pull=GPIO_NOPULL;
    p.Speed=GPIO_SPEED_FREQ_LOW;
    p.Pin=GPIO_PIN_0; HAL_GPIO_Init(GPIOB,&p);
    p.Pin=GPIO_PIN_11; HAL_GPIO_Init(GPIOF,&p);
}

static void local_touch_stop(void)
{
    local_touch_online=0;
    local_bus_mode(GPIO_MODE_INPUT);
}

static void local_touch_init(void)
{
    if (lcddev.id != TP_LCD_ID || lcddev.width != TP_WIDTH || lcddev.height != TP_HEIGHT)
        return; /* Do not even enable or set the touch GPIO for other panels. */
    local_bus_mode(GPIO_MODE_INPUT);
    for (unsigned i=0; i<8U; ++i) {
        delay_us(1000U);
        if (!read_scl() || !read_sda())
            return; /* Never enable the output on an occupied bus. */
    }
    local_bus_mode(GPIO_MODE_OUTPUT_OD);
    local_i2c_start=HAL_GetTick();
    if (gt_identify(&local_gt) != GT_OK) {
        local_touch_stop();
        return;
    }
    local_touch_last=HAL_GetTick();
    local_tap.since=local_touch_last;
    local_touch_online=1;
}

int local_touch_enabled(void)
{
    return local_touch_online;
}

#endif

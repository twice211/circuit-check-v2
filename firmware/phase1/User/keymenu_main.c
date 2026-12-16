/* Opt-in key/LCD self-test. No ADC, sensor, touch, relay or modem operation. */
#if !defined(PROBE_DIAG_MODE) || PROBE_DIAG_MODE != 8
#error Build keymenu_main.c only with the isolated keymenu target
#endif

#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LCD/lcd.h"
#include "keymenu_ui.h"

int main(void)
{
    KeyMenu menu = {0};
    HAL_Init();
    sys_stm32_clock_init(336, 8, 2, 7);
    delay_init(168);
    usart_init(115200); /* lcd_init() already prints the display ID. */
    lcd_init();
    lcd_display_dir(1);
    init_keys();
    int ready = start_screen();
    printf("KEYMENU lcd=0x%04X size=%ux%u ui=%s touch=OFF measure=LOCKED 4g=OFF\r\n",
           (unsigned)lcddev.id, (unsigned)lcddev.width, (unsigned)lcddev.height,
           ready ? "DRAWN" : "UNSUPPORTED_SIZE");
    fflush(stdout);
    if (ready)
        status(&menu);
    BoardKeys keys = board_keys_begin(HAL_GetTick());
    for (;;) {
        __WFI(); /* SysTick wakes once per millisecond; no wait for a key release. */
        uint32_t now = HAL_GetTick();
        if (ready && now != keys.last_ms)
            navigate(&menu, board_keys_poll(&keys, now, board_down()));
    }
}

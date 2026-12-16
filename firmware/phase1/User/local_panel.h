#ifndef CIRCUIT_CHECK_LOCAL_PANEL_H
#define CIRCUIT_CHECK_LOCAL_PANEL_H

#include "keymenu_ui.h"
#include "adc_ui.h"

/* Only SysTick writes head, only the foreground writes tail. No HAL calls for
 * UART, LCD or ADC in the interrupt. A full queue drops the newest key, never
 * blocks sampling, and never invents a replacement event. */
static volatile uint8_t key_queue[4], key_head, key_tail, key_enabled;
static uint8_t local_menu_open;

static void local_keys_init(void)
{
    if (lcddev.width >= 320U && lcddev.height >= 240U) {
        init_keys();
        key_enabled = 1;
    }
}

/* Called after HAL_IncTick(). The zeroed, unarmed initial state deliberately
 * requires a stable release, including if KEY0 was held at boot. */
void local_keys_tick(void)
{
    static BoardKeys keys;
    if (key_enabled) {
        uint8_t event = board_keys_poll(&keys, HAL_GetTick(), board_down());
        uint8_t next = (key_head + 1U) & 3U;
        if (event && next != key_tail) {
            key_queue[key_head] = event;
            key_head = next;
        }
    }
}

static void local_service_key(void)
{
    static KeyMenu menu;
    if (key_tail == key_head)
        return;
    uint8_t key = key_queue[key_tail];
    key_tail = (key_tail + 1U) & 3U;
    if (!local_menu_open) {
        if (key == BK_NEXT && start_screen()) {
            local_menu_open = 1;
            navigate(&menu, BK_HOME);
        }
    } else if (key == BK_HOME || (key == BK_INFO && menu.cursor == 0)) {
        local_menu_open = 0;
        adc_ui_init();  /* invalidate caches: draw a fresh frame, not stale digits */
    } else {
        navigate(&menu, key);
    }
}

/* SysTick and USART1 IRQs can wake the core. The elapsed check is safe
 * across tick wrap. No waiting for a release, no redraw in the ADC burst. */
static void local_wait_frame(void)
{
    uint32_t start = HAL_GetTick();
    do {
        __WFI();
        local_service_key();
    } while (HAL_GetTick() - start < 100U);
}

#endif

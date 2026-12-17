#ifndef CIRCUIT_CHECK_LOCAL_PANEL_H
#define CIRCUIT_CHECK_LOCAL_PANEL_H

#include "keymenu_ui.h"
#include "adc_ui.h"
#if PROBE_IS_LOCAL_TOUCH
#include "local_touch_hw.h"
#include "local_touch_layout.h"
#endif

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

#if PROBE_IS_LOCAL_TOUCH
static KeyMenu touch_menu;

static void touch_back_draw(void)
{
    if (lcddev.width != TP_WIDTH || lcddev.height != TP_HEIGHT)
        return;
    lcd_fill(TP_BACK_LEFT, TP_BACK_TOP, TP_BACK_RIGHT, TP_BACK_BOTTOM,
             local_touch_online ? KM_ACCENT : KM_BG);
    if (local_touch_online)
        centered(TP_BACK_LEFT, TP_BACK_TOP+5U, TP_BACK_RIGHT-TP_BACK_LEFT+1U, "BACK", KM_BG);
}

static void touch_menu_enter(void)
{
    if (!start_screen()) return;
    local_menu_open=1;
    navigate(&touch_menu,BK_HOME);
    touch_back_draw();
}

static void touch_menu_leave(void)
{
    local_menu_open=0;
    adc_ui_init(); /* do not show stale data on return */
}

static unsigned touch_target(unsigned x, unsigned y)
{
    if (!local_menu_open)
        return x >= TP_MENU_LEFT && x <= TP_MENU_RIGHT &&
               y >= TP_MENU_TOP && y <= TP_MENU_BOTTOM ? TP_OPEN : 0U;
    if (x>=TP_BACK_LEFT && x<=TP_BACK_RIGHT && y>=TP_BACK_TOP && y<=TP_BACK_BOTTOM)
        return TP_BACK;
    const unsigned w=(lcddev.width-3U*gap)/2U;
    const unsigned h=(bottom-top)/4U;
    if (y < top || y >= bottom || x < gap) return 0;
    const unsigned row=(y-top)/h;
    const unsigned col=(x-gap)/(w+gap);
    if (row>=4U || col>=2U || (x-gap)%(w+gap)>=w || (y-top)%h>=h-gap)
        return 0;
    return TP_TILE0+row*2U+col;
}

static void local_service_touch(void)
{
    const uint32_t now=HAL_GetTick();
    if (!local_touch_online || now-local_touch_last < 12U) return;
    local_touch_last=now;
    local_i2c_start=now;
    GTFrame f;
    if (gt_frame(&local_gt,&f) != GT_OK) {
        local_touch_stop();
        if (local_menu_open) touch_back_draw(); else adc_ui_local_hint();
        return; /* no retries after faults; keep ADC/UART and keys */
    }
    if (key_head != key_tail || board_down()) {
        local_tap_cancel(&local_tap,now,f.count);
        if (f.fresh && !f.count) local_tap.stage=TAP_QUIET;
        return; /* no touch action while a physical key is down or queued */
    }
    unsigned x=0,y=0,target=0;
    if (f.fresh && f.count==1U && local_touch_xy(f.raw_x,f.raw_y,&x,&y))
        target=touch_target(x,y);
    const unsigned event=local_tap_step(&local_tap,now,f.fresh,f.count,target,x,y);
    if (event==TP_OPEN) {
        touch_menu_enter();
    } else if (event==TP_TILE0 || event==TP_BACK) {
        touch_menu_leave();
    } else if (event>TP_TILE0 && event<TP_BACK) {
        const unsigned current=event-TP_TILE0;
        if (touch_menu.cursor != current) {
            tile(touch_menu.cursor,0);
            touch_menu.cursor=(uint8_t)current;
            tile(current,1);
        }
        touch_menu.detail=1;
        status(&touch_menu); /* locked: show reason, never enable new hardware */
    }
}

static void local_service_key(void)
{
    if (key_tail==key_head) return;
    const uint8_t key=key_queue[key_tail];
    key_tail=(key_tail+1U)&3U;
    local_tap_cancel(&local_tap,HAL_GetTick(),0);
    if (!local_menu_open) {
        if (key==BK_NEXT) touch_menu_enter();
    } else if (key==BK_HOME || (key==BK_INFO && touch_menu.cursor==0)) {
        touch_menu_leave();
    } else {
        navigate(&touch_menu,key);
    }
}
#else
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

#endif

/* SysTick and USART1 IRQs can wake the core. The elapsed check is safe
 * across tick wrap. No waiting for a release, no redraw in the ADC burst. */
static void local_wait_frame(void)
{
    uint32_t start = HAL_GetTick();
    do {
        __WFI();
        local_service_key();
#ifdef CC_TUYA_CELL
        cell_board_poll();
#endif
#if PROBE_IS_LOCAL_TOUCH
        local_service_touch();
#endif
    } while (HAL_GetTick() - start < 100U);
}

#endif

/* Synthetic input for the real foreground loop and SysTick handler.
 * Simulated time crosses uint32 wrap during a valid press. */
static int supported(void)
{
    return lcddev.width >= 320 && lcddev.height >= 240;
}

static void save_screen(const char *label)
{
    const char *dir = getenv("LOCAL_RGB565_DIR");
    if (dir) {
        char path[1024];
        int n = snprintf(path, sizeof(path), "%s/%s.rgb565", dir, label);
        assert(n > 0 && (size_t)n < sizeof(path));
        FILE *f = fopen(path, "wb");
        assert(f);
        for (unsigned y = 0; y < lcddev.height; ++y)
            assert(fwrite(image[y], 2, lcddev.width, f) == lcddev.width);
        assert(fclose(f) == 0);
    }
}

static void tick(unsigned mask)
{
    port_e.IDR = ~mask;
    SysTick_Handler();
}

static void next_interrupt(void)
{
    unsigned t = simulated_ms + 1;
    assert(t <= 2600);
    unsigned mask = 0;
    if (t < 40) mask = 16;                       /* held at boot */
    if (t >= 90 && t < 102) mask = 16;           /* bounce */
    if (t >= 132 && t < 170) mask = 16 | 8;      /* chord */
    if (t >= 170 && t < 215) mask = 8;           /* no intervening release */
    if (t >= 260 && t < 440) mask = 16;          /* one menu open, long hold */
    if (t >= 510 && t < 560) mask = 16;          /* select Current */
    if (t >= 592 && t < 630) mask = 8;           /* locked reason */
    if (t >= 685 && t < 728) mask = 4;           /* back */
    if (t >= 770 && t < 819) mask = 16;          /* menu */
    if (t >= 850 && t < 905) mask = 8;           /* open Voltage */
    if (t >= 955 && t < 1005) mask = 16;
    if (t >= 1050 && t < 2170 && (t - 1050) % 80 < 40)
        mask = ((t - 1050) / 80) % 2 ? 8 : 16;  /* inspect all seven locks */
    if (t >= 2170 && t < 2210) mask = 4;
    if (supported()) {
        if (t <= 285) assert(!local_menu_open && screen_count == 1);
        if (t == 286 || t == 500) {
            assert(local_menu_open && menu_count == 1);
            assert(!strcmp(overlay, "VOLTAGE / K1 OPEN"));
            assert(image[top][gap] == KM_ACCENT && image[top][lcddev.width-gap-2] == KM_TILE);
            if (t == 286) save_screen("menu");
        }
        if (t == 536) {
            assert(image[top][gap] == KM_TILE && image[top][lcddev.width-gap-2] == KM_ACCENT);
            assert(!strcmp(overlay, "LOCKED / K1 INFO"));
        }
        if (t == 618) {
            assert(local_menu_open && !strcmp(overlay, "LOCKED / INA226 OFF"));
            save_screen("locked");
        }
        if (t == 711 || t == 876 || t == 2196) {
            assert(!local_menu_open && panel.last_mv[0] == UINT16_MAX);
            assert(panel.last_mv[1] == UINT16_MAX && panel.last_fixture == UINT8_MAX);
        }
        if (t >= 1156 && t <= 2116 && (t - 1156) % 160 == 0) {
            unsigned selected = (t - 1156) / 160 + 1;
            assert(local_menu_open && !strcmp(overlay, reasons[selected]));
            assert(!strncmp(overlay, "LOCKED / ", 9));
        }
    }
    tick(mask);
    assert(simulated_ms == t);
}

static void end_sample(void)
{
    assert(configured == 2 && starts == stops && gpio_a == 1);
    assert(simulated_ms == 100 * (frame - 1));
    assert(gpio_e == (unsigned)supported() && gpio_enabled == gpio_e);
    if (!supported()) {
        assert(!panel.ready && !screen_count && !local_menu_open && !key_enabled);
    } else if (!local_menu_open) {
        assert(panel.ready && hint_count >= 1);
        if (frame == 1) assert(panel.sign_state == 1 && panel.last_fixture == FIXTURE_RETEST);
        if (frame == 2) {
            assert(panel.sign_state == 3 && panel.last_mv[0] == UINT16_MAX);
            save_screen("timeout");
        }
        if (frame == 3) assert(panel.sign_state == 2 && panel.last_mv[1] == UINT16_MAX);
        if (frame == 23) {
            assert(panel.sign_state == 1 && panel.last_fixture == FIXTURE_SUSPECT_OPEN);
            save_screen("open");
        }
        if (frame == 27) {
            assert(panel.sign_state == 0 && panel.last_fixture == FIXTURE_NORMAL);
            assert(screen_count == 7 && menu_count == 3 && hint_count == 4);
            save_screen("normal");
        }
    } else {
        /* Updating the ADC/UI behind the menu must not repaint the voltage page. */
        assert(image[0][0] == KM_BG);
    }
    service_tx();
    starts = stops = configured = 0;
    if (++frame > 27) {
        if (supported()) {
            /* Foreground stalls for 300 ms while SysTick continues: a complete
             * 40 ms click is buffered, and a fourth event cannot overwrite it. */
            assert(key_head == key_tail && !local_menu_open);
            unsigned before = screen_count;
            for (unsigned i = 0; i < 320; ++i)
                tick(i % 80 < 40 ? (i < 160 ? 16 : 8) : 0);
            assert(screen_count == before && !local_menu_open);
            local_service_key();
            assert(local_menu_open && !strcmp(overlay, "VOLTAGE / K1 OPEN"));
            local_service_key();
            assert(!strcmp(overlay, "LOCKED / K1 INFO"));
            local_service_key();
            assert(!strcmp(overlay, "LOCKED / INA226 OFF") && key_tail == key_head);
        }
        exit(0);
    }
}

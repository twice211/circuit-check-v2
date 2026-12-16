static void touch_tick(void)
{
    const unsigned t=simulated_ms+1;
    unsigned mask=0;
    if (hw_scenario==0 && t>=1320 && t<1415) mask=8; /* KEY1 blocks tap */
    if (t>=1730 && t<1790) mask=16;
    if (t>=1850 && t<1910) mask=16;
    if (t>=1940 && t<2010) mask=8;
    if (t>=2070 && t<2130) mask=4;
    port_e.IDR=~mask;
    SysTick_Handler();
}
static void next_interrupt(void)
{
    /* Checks occur during application scheduling, never from the bus ISR. */
    static unsigned step;
    static const unsigned checks[]={170,222,288,420,560,850,1000,1150,1480,1650,1820,2040,2160};
    const unsigned t=simulated_ms;
    if (step<sizeof(checks)/sizeof(checks[0]) && t>=checks[step]) {
        if (hw_scenario==0) {
            switch(step) {
            case 0: case 1: assert(local_touch_online && !local_menu_open); break;
            case 2:
                assert(local_menu_open && !strcmp(overlay,"BACK") && touch_menu.cursor==0);
                assert(image[TP_BACK_TOP][TP_BACK_LEFT]==KM_ACCENT);
                break;
            case 3:
                assert(local_menu_open && touch_menu.cursor==1 && !strcmp(overlay,"LOCKED / INA226 OFF"));
                break;
            case 4: case 5:
                assert(!local_menu_open && local_touch_online);
                break;
            case 6:
                assert(local_menu_open && touch_menu.cursor==0);
                break;
            case 7: case 8:
                assert(!local_menu_open && local_touch_online);
                break;
            case 9:
                assert(!local_menu_open && !local_touch_online && nacks==1 && !bus_on);
                break;
            }
        } else {
            assert(!local_touch_online && !bus_on);
            if (step<=9) assert(!local_menu_open);
        }
        if (step==10) assert(local_menu_open && touch_menu.cursor==0);
        if (step==11) assert(local_menu_open && touch_menu.cursor==1 && !strcmp(overlay,"LOCKED / INA226 OFF"));
        if (step==12) assert(!local_menu_open);
        ++step;
    }
    assert(t<3000);
    touch_tick();
}

static void end_sample(void)
{
    assert(configured==2 && starts==stops && gpio_a==1 && gpio_e==1);
    assert(panel.ready && pending); /* measurements/serial continue in the menu */
    static unsigned last_end;
    if (frame>1) assert(simulated_ms-last_end>=100U && simulated_ms-last_end<=107U);
    last_end=simulated_ms;
    service_tx();
    starts=stops=configured=0;
    if (++frame>27) {
        if (hw_scenario==0) {
            assert(id_reads==2 && status_reads>100 && coord_reads==9);
            assert(clears==REPORTS && nacks==1 && input_modes==4 && od_modes==2);
        } else if (hw_scenario==1 || hw_scenario==5) { /* ID/size mismatch */
            assert(!id_reads && !pin_writes && !input_modes && !od_modes);
        } else if (hw_scenario==2) { /* bus already low before probing */
            assert(!id_reads && !od_modes && input_modes==2 && pin_writes==2);
        } else { /* wrong PID at either read or first address NACK */
            assert(id_reads==(hw_scenario==3?2U:hw_scenario==6?1U:0U));
            assert(nacks==(hw_scenario==4?1U:0U) && input_modes==4 && od_modes==2);
        }
        if (hw_scenario) assert(!status_reads && !coord_reads && !clears);
        assert(!local_touch_online && !local_menu_open && !bus_on);
        assert(touch_b.mode==GPIO_MODE_INPUT && touch_f.mode==GPIO_MODE_INPUT);
        exit(0);
    }
}

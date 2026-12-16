/* Synthetic GT911 slave on two simulated open-drain wires. Note the
 * production driver calls the real ADC/UI/main/SysTick paths in this test. */
enum { GPIO_PIN_0=1, GPIO_PIN_11=2048, GPIO_MODE_OUTPUT_OD=17,
       GPIO_SPEED_FREQ_LOW=0, GPIO_PIN_RESET=0, GPIO_PIN_SET=1 };
typedef struct { uint32_t IDR, mode; } TouchPort;
static TouchPort touch_b={GPIO_PIN_0,0}, touch_f={GPIO_PIN_11,0};
#define GPIOB (&touch_b)
#define GPIOF (&touch_f)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOF_CLK_ENABLE() ((void)0)
static unsigned hw_scenario;
static unsigned input_modes, od_modes, pin_writes;
static unsigned id_reads, status_reads, coord_reads, clears, nacks;
static unsigned host_clk=1, host_data=1, slave_low, bus_on;
static unsigned active, phase, bitpos, octet, read_dir, ack, read_index, reg;
static unsigned read_address;
static unsigned report;
static uint32_t usec;
typedef struct { unsigned at,n,x,y; } TouchPlan;
static const TouchPlan plan[] = {
    {24,1,660,123},{70,0,0,0},      /* stale initial contact ignored */
    {185,1,660,123},{230,0,0,0},    /* open on release */
    {330,1,590,120},{380,0,0,0},    /* locked Current reason */
    {455,1,700,451},{500,0,0,0},    /* Back */
    {615,1,650,123},{657,1,400,400},{710,0,0,0}, /* cancel drag */
    {770,2,700,130},{821,0,0,0},    /* cancel multi-touch */
    {900,1,660,123},{952,0,0,0},    /* open again */
    {1030,1,142,123},{1092,0,0,0},  /* Voltage */
    {1330,1,660,123},{1390,0,0,0}   /* overlapping physical key */
};
#define REPORTS (sizeof(plan)/sizeof(*plan))

static void synthetic_pins(void)
{
    touch_b.IDR=(host_clk && hw_scenario!=2) ? GPIO_PIN_0 : 0;
    touch_f.IDR=(host_data && !slave_low) ? GPIO_PIN_11 : 0;
}

static unsigned value_from_gt(void)
{
    if (reg==0x8140) {
        static const uint8_t pid[]={'9','1','1',0};
        assert(read_index<4);
        if (((hw_scenario==3 && id_reads==2) || (hw_scenario==6 && id_reads==1)) && read_index==3)
            return '0';
        return pid[read_index];
    }
    assert(id_reads==2 && hw_scenario==0);
    const TouchPlan *p=report<REPORTS ? &plan[report] : &plan[REPORTS-1];
    if (reg==0x814e) {
        assert(read_index==0);
        return report<REPORTS && simulated_ms>=p->at ? (0x80|p->n) : 0;
    }
    assert(reg==0x8150 && report<REPORTS && p->n==1 && read_index<4);
    unsigned raw=read_index<2 ? p->y : 800U-p->x;
    return (raw >> (8U*(read_index%2U)))&255U;
}

static void receive_octet(unsigned v)
{
    ack=1;
    if (phase==0) {
        assert(v==0xba || v==0xbb);
        read_address=v==0xbb;
        if (hw_scenario==4 || (hw_scenario==0 && simulated_ms>=1550U)) {
            assert(!read_address);
            ack=0; ++nacks;
        } else if (read_address) {
            switch (reg) {
            case 0x8140: ++id_reads; break;
            case 0x814e: ++status_reads; break;
            case 0x8150: ++coord_reads; break;
            default: assert(!"unexpected I2C register");
            }
        }
    } else if (phase==1) {
        assert(v==0x81); reg=v<<8;
    } else if (phase==2) {
        reg|=v; assert(reg==0x8140 || reg==0x814e || reg==0x8150);
    } else {
        assert(phase==3 && reg==0x814e && v==0 && id_reads==2);
        assert(report<REPORTS && simulated_ms>=plan[report].at); /* valid-ready only */
        ++report; ++clears;
    }
}

static void clk_rising(void)
{
    if (!active) return;
    if (read_dir) {
        if (bitpos<8) {
            assert(host_data);
            slave_low=!(value_from_gt() & (128U>>bitpos));
            ++bitpos;
        } else {
            bitpos=0; ++read_index;
            if (host_data) active=0; /* master's final NACK */
        }
    } else if (bitpos<8) {
        octet=2U*octet+host_data;
        if (++bitpos==8) receive_octet(octet);
    } else {
        assert(host_data);
        slave_low=ack;
        if (phase++==0 && read_address && ack)
            read_dir=1;
        bitpos=octet=0;
    }
}

static void HAL_GPIO_WritePin(TouchPort *p, unsigned pin, unsigned high)
{
    assert((p==GPIOB && pin==GPIO_PIN_0) || (p==GPIOF && pin==GPIO_PIN_11));
    ++pin_writes;
    if (!high) assert(bus_on && p->mode==GPIO_MODE_OUTPUT_OD);
    if (p==GPIOB) {
        unsigned old=host_clk;
        host_clk=high;
        if (bus_on && host_clk && !old) clk_rising();
        if (!host_clk) slave_low=0;
    } else {
        unsigned old=host_data;
        host_data=high;
        if (bus_on && host_clk && old!=high) {
            active=!high; phase=bitpos=octet=read_dir=read_index=0;
            slave_low=0;
        }
    }
    synthetic_pins();
}

static void touch_gpio_init(uintptr_t port,const GPIO_InitTypeDef *p)
{
    assert(p->Pull==GPIO_NOPULL && p->Speed==GPIO_SPEED_FREQ_LOW);
    assert(p->Mode==GPIO_MODE_INPUT || p->Mode==GPIO_MODE_OUTPUT_OD);
    if (port==(uintptr_t)GPIOB) {
        assert(p->Pin==GPIO_PIN_0); touch_b.mode=p->Mode;
    } else {
        assert(port==(uintptr_t)GPIOF && p->Pin==GPIO_PIN_11);
        touch_f.mode=p->Mode;
    }
    if (p->Mode==GPIO_MODE_INPUT) ++input_modes; else ++od_modes;
    bus_on=touch_b.mode==GPIO_MODE_OUTPUT_OD && touch_f.mode==GPIO_MODE_OUTPUT_OD;
    synthetic_pins();
}

static void touch_tick(void);
static void delay_us(unsigned n)
{
    assert(n==6 || n==1000);
    if (n==6) assert(bus_on); else assert(!bus_on);
    usec+=n;
    if (usec>=1000) {
        usec-=1000;
        touch_tick();
    }
}

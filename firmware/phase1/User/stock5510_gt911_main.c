#if PROBE_DIAG_MODE != 12 || !defined(CC_STOCK5510_GT911_DRAW)
#error Explicit stock 5510/GT911/0x5d draw profile required
#endif
#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LCD/lcd.h"
#include "stock5510_id_gate.h"
#include "stock5510_gt911_logic.h"
#include <stdio.h>
#include <string.h>

static void io_scl(int high) { HAL_GPIO_WritePin(GPIOB,GPIO_PIN_0,high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static void io_sda(int high) { HAL_GPIO_WritePin(GPIOF,GPIO_PIN_11,high ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static int read_scl(void) { return !!(GPIOB->IDR & GPIO_PIN_0); }
static int read_sda(void) { return !!(GPIOF->IDR & GPIO_PIN_11); }
static void pause_half(void) { delay_us(6); }
#include "stock5510_gt911_wire.h"

enum { BG=0x08a4, BAR=0x18e7, FG=0xffff, INK=0x867f, PASS=0x47e0, WARN=0xff24 };
static void bus_mode(uint32_t mode)
{
    GPIO_InitTypeDef p={0};
    __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOF_CLK_ENABLE();
    io_sda(1); io_scl(1); /* release before changing mode */
    p.Mode=mode; p.Pull=GPIO_NOPULL; p.Speed=GPIO_SPEED_FREQ_LOW;
    p.Pin=GPIO_PIN_0; HAL_GPIO_Init(GPIOB,&p);
    p.Pin=GPIO_PIN_11; HAL_GPIO_Init(GPIOF,&p);
}
static unsigned keys(void)
{
    uint32_t k=~GPIOE->IDR;
    return (k&GPIO_PIN_4 ? 1U:0U)|(k&GPIO_PIN_3 ? 2U:0U)|(k&GPIO_PIN_2 ? 4U:0U);
}
static void text(unsigned x,unsigned y,const char *s,unsigned color)
{
    for (;*s && x+12<=800;++s,x+=12) lcd_show_char(x,y,*s,24,1,color);
}
static void halt(void){for (;;) __WFI();}
static void stop(const char *why)
{
    bus_mode(GPIO_MODE_INPUT);
    lcd_fill(0,420,799,479,BAR);
    text(18,430,why,WARN); text(18,454,"STOPPED / TOUCH PINS RELEASED",FG);
    printf("GT911 STOP: %s\r\n",why); fflush(stdout); halt();
}
static void spot(unsigned k,unsigned color)
{
    unsigned x=spots[k].x,y=spots[k].y;
    lcd_fill(x-25,y-25,x+25,y-24,color); lcd_fill(x-25,y+24,x+25,y+25,color);
    lcd_fill(x-25,y-23,x-24,y+23,color); lcd_fill(x+24,y-23,x+25,y+23,color);
    char label[2]={'1'+(char)k,0};
    text(x-7,y-12,label,color);
}
static void canvas(void)
{
    lcd_clear(BG);
    lcd_fill(0,0,799,61,BAR);
    text(18,7,"GT911 / 0x5D / DRAW AND TOUCH 1-5",FG);
    text(18,33,"KEY1: CLEAR  /  KEY2: STOP",INK);
    for (unsigned k=0;k<TARGET_COUNT;++k) spot(k,FG);
}
static void hud(const Draw *d,const GTFrame *f,const Stroke *s)
{
    char out[65];
    unsigned hits=0;
    for (unsigned k=0;k<TARGET_COUNT;++k) hits+=(d->hits>>k)&1U;
    lcd_fill(0,420,799,479,BAR);
    snprintf(out,sizeof out,"TARGETS %u/5   %s",hits,hits==5 ? "ALL FIVE HIT" : "DRAW A LINE");
    text(18,427,out,hits==5 ? PASS : FG);
    if (f && s && s->ink) {
        snprintf(out,sizeof out,"X=%u Y=%u   RAW=%u,%u",s->to.x,s->to.y,f->raw_x,f->raw_y);
        text(18,452,out,INK);
    }
}
static void dot(int x,int y)
{
    unsigned xmin=x>0 ? x-1 : 0, xmax=x<799 ? x+1 : 799;
    unsigned ymin=y>CANVAS_TOP ? y-1 : CANVAS_TOP, ymax=y<CANVAS_BOTTOM ? y+1 : CANVAS_BOTTOM;
    lcd_fill(xmin,ymin,xmax,ymax,INK);
}
static void draw(Stroke s)
{
    int x=s.from.x,y=s.from.y,a=s.to.x,b=s.to.y;
    int dx=difference(x,a),dy=-(int)difference(y,b);
    int sx=x<a?1:-1,sy=y<b?1:-1,e=dx+dy;
    for (;;) {
        dot(x,y);
        if (x==a && y==b) break;
        int twice=e*2;
        if (twice>=dy){e+=dy;x+=sx;}
        if (twice<=dx){e+=dx;y+=sy;}
    }
}
int main(void)
{
    HAL_Init(); sys_stm32_clock_init(336,8,2,7);
    delay_init(168); usart_init(115200); lcd_init(); lcd_display_dir(1);
    printf("GT911 LOCKED LCD=%04X %ux%u\r\n",(unsigned)lcddev.id,
           (unsigned)lcddev.width,(unsigned)lcddev.height); fflush(stdout);
    if (!panel_ok(lcddev.id,lcddev.width,lcddev.height)) {
        puts("LCD MISMATCH / TOUCH PINS UNTOUCHED"); fflush(stdout); halt();
    }
    lcd_clear(BG);
    text(36,64,"CIRCUITCHECK / TOUCH DRAW TEST",FG);
    text(36,119,"LCD 5510 / 800 x 480",PASS);
    text(36,177,"GT911 / 0x5D ONLY",INK);
    text(36,246,"HOLD KEY0 FOR 2 SECONDS",FG);
    text(36,278,"THEN RELEASE KEY0",FG);
    text(36,360,"NO TOUCH RESET / NO CONFIG WRITE",INK);
    __HAL_RCC_GPIOE_CLK_ENABLE();
    GPIO_InitTypeDef k={0};
    k.Pin=GPIO_PIN_4|GPIO_PIN_3|GPIO_PIN_2; k.Mode=GPIO_MODE_INPUT; k.Pull=GPIO_PULLUP;
    HAL_GPIO_Init(GPIOE,&k);
    Gate g={0};
    while (!gate_step(&g,HAL_GetTick(),keys())) delay_ms(5);
    bus_mode(GPIO_MODE_INPUT);
    for (unsigned i=0;i<8;++i) {
        delay_ms(1);
        if (!read_sda() || !read_scl()) stop("BUS NOT IDLE / NO PROBE");
    }
    text(36,398,"READING GT911 ID...",FG);
    bus_mode(GPIO_MODE_OUTPUT_OD);
    GT911 dev={0};
    const enum GTResult id=gt_identify(&dev);
    if (id != GT_OK) stop(id==GT_WRONG_ID ? "UNEXPECTED TOUCH ID" :
                           id==GT_NO_ACK ? "GT911 NO ACK" : "GT911 ID I2C ERROR");
    puts("GT911 ID=39 31 31 00 / 0x5D / DRAW"); fflush(stdout);
    Draw state={0}; unsigned prev=0;
    canvas(); hud(&state,0,0);
    for (;;) {
        unsigned nowkeys=keys();
        if (nowkeys&4U) stop("STOPPED BY KEY2");
        if ((nowkeys&2U) && !(prev&2U)) {
            state=(Draw){0}; canvas(); hud(&state,0,0);
        }
        prev=nowkeys;
        GTFrame frame;
        enum GTResult r=gt_frame(&dev,&frame);
        if (r != GT_OK) stop(r==GT_BAD_FRAME?"INVALID GT911 REPORT":"GT911 DATA I2C ERROR");
        Stroke s=gt_stroke(&state,HAL_GetTick(),frame.fresh,frame.count,frame.raw_x,frame.raw_y);
        if (s.ink) {
            draw(s);
            for (unsigned i=0;i<TARGET_COUNT;++i)
                if (s.new_hits&(1U<<i)) spot(i,PASS);
            /* Show new coordinates at 10 Hz, immediately on a new target. */
            static uint32_t last_hud;
            uint32_t now=HAL_GetTick();
            if (s.new_hits || now-last_hud>=100U) {
                hud(&state,&frame,&s); last_hud=now;
                printf("GT911 x=%u y=%u raw=%u,%u hit=%02X\r\n",
                       s.to.x,s.to.y,frame.raw_x,frame.raw_y,state.hits); fflush(stdout);
            }
        }
        delay_ms(8);
    }
}

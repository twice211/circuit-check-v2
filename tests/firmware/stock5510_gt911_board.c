/* Host mock of the actual main entry path, not just a logic helper. */
#include <assert.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
enum { GPIO_PIN_0=1,GPIO_PIN_2=4,GPIO_PIN_3=8,GPIO_PIN_4=16,GPIO_PIN_11=2048,
       GPIO_MODE_INPUT=0,GPIO_MODE_OUTPUT_OD=17,GPIO_NOPULL=0,GPIO_PULLUP=1,
       GPIO_SPEED_FREQ_LOW=0,GPIO_PIN_RESET=0,GPIO_PIN_SET=1 };
typedef struct { uint32_t IDR,mode; } PinPort;
typedef struct { uint32_t Pin,Mode,Pull,Speed; } GPIO_InitTypeDef;
static PinPort b={1,0},e={31,0},f={2048,0};
#define GPIOB (&b)
#define GPIOE (&e)
#define GPIOF (&f)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOE_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOF_CLK_ENABLE() ((void)0)
static struct {unsigned id,width,height;} lcddev={0x5510,800,480};
static uint32_t tick;
static unsigned scenario, active, bus_calls, od_count;
static jmp_buf exit_mock;
static void HAL_Init(void){}
static void usart_init(unsigned a){assert(a==115200);}
static void sys_stm32_clock_init(unsigned a,unsigned b0,unsigned c,unsigned d){assert(a&&b0&&c&&d);}
static void delay_init(unsigned a){assert(a==168);}
static void lcd_init(void){}
static void lcd_display_dir(unsigned a){assert(a==1);}
static void lcd_clear(unsigned c){assert(c&&lcddev.id==0x5510);}
static void lcd_fill(unsigned x,unsigned y,unsigned xx,unsigned yy,unsigned c)
{ assert(c && x<=xx && y<=yy && xx<800 && yy<480); }
static void lcd_show_char(unsigned x,unsigned y,char c,unsigned size,unsigned m,unsigned color)
{ assert(x+size/2<=800 && y+size<=480 && c && m==1 && color); }
static void HAL_GPIO_Init(PinPort *p,GPIO_InitTypeDef *v)
{
    if (p==GPIOE) {
        assert(v->Pin==(GPIO_PIN_2|GPIO_PIN_3|GPIO_PIN_4) && v->Mode==GPIO_MODE_INPUT);
        return;
    }
    assert((p==GPIOB && v->Pin==GPIO_PIN_0) || (p==GPIOF && v->Pin==GPIO_PIN_11));
    assert(v->Pull==GPIO_NOPULL && tick>=1550);
    assert(v->Mode==GPIO_MODE_INPUT || v->Mode==GPIO_MODE_OUTPUT_OD);
    ++bus_calls;
    if(v->Mode==GPIO_MODE_OUTPUT_OD) {
        ++od_count; assert(scenario==0 && tick>=1558);
    }
    p->mode=v->Mode;
}
static void HAL_GPIO_WritePin(PinPort *p,uint32_t n,int high)
{
    assert((p==GPIOB && n==GPIO_PIN_0) || (p==GPIOF && n==GPIO_PIN_11));
    assert(tick>=1550);
    if (!high) assert(p->mode==GPIO_MODE_OUTPUT_OD && od_count==2);
    if (p->mode==GPIO_MODE_OUTPUT_OD) p->IDR = high ? n : 0;
}
static void delay_ms(unsigned n)
{
    tick+=n;
    e.IDR=31;
    if (scenario==3 || (tick>=150 && tick<1500)) e.IDR &= ~GPIO_PIN_4;
    if (tick>1700) longjmp(exit_mock,2);
}
static void delay_us(unsigned n){assert(n==6 && od_count==2);}
static uint32_t HAL_GetTick(void){return tick;}
static void __WFI(void){longjmp(exit_mock,1);}
#define PROBE_DIAG_MODE 12
#define CC_STOCK5510_GT911_DRAW 1
#define main firmware_entry
#include "stock5510_gt911_main.c"
#undef main
int main(int argc,char **argv)
{
    assert(argc==2); scenario=atoi(argv[1]);
    if (scenario==1) lcddev.id=0x9806;
    if (scenario==2) b.IDR=0;
    e.IDR=(scenario==3 ? 15 : 31);
    active=setjmp(exit_mock);
    if (!active) firmware_entry();
    assert(b.mode==GPIO_MODE_INPUT && f.mode==GPIO_MODE_INPUT);
    if (!scenario) assert(active==1 && od_count==2 && bus_calls==6); /* released after NACK */
    if (scenario==1) assert(active==1 && !od_count && !bus_calls);
    if (scenario==2) assert(active==1 && !od_count && bus_calls==4); /* no output on busy bus */
    if (scenario==3) assert(active==2 && !od_count && !bus_calls); /* held at power-on */
    puts("GT911 synthetic board guard passed"); return 0;
}

#include <assert.h>
#include "local_tap.h"

static unsigned down(LocalTap *t,uint32_t n,unsigned count,unsigned target,unsigned x,unsigned y)
{
    return local_tap_step(t,n,1,count,target,x,y);
}
static unsigned up(LocalTap *t,uint32_t n)
{
    return down(t,n,0,0,0,0);
}
static unsigned silence(LocalTap *t,uint32_t n)
{
    return local_tap_step(t,n,0,0,0,0,0);
}
int main(void)
{
    const unsigned menu=TP_OPEN;
    unsigned x,y;
    assert(local_touch_xy(0,0,&x,&y) && x==799 && y==0);
    assert(local_touch_xy(479,800,&x,&y) && x==0 && y==479);
    assert(local_touch_xy(124,140,&x,&y) && x==660 && y==124);
    assert(!local_touch_xy(480,200,&x,&y) && !local_touch_xy(280,801,&x,&y));
    LocalTap tap={0};
    assert(silence(&tap,119)==0 && tap.stage==TAP_QUIET);
    assert(down(&tap,119,1,menu,650,120)==0 && tap.stage==TAP_BLOCKED);
    assert(silence(&tap,225)==0 && tap.stage==TAP_BLOCKED);
    assert(up(&tap,255)==0 && tap.stage==TAP_ARMED);
    assert(down(&tap,290,1,menu,650,120)==0 && tap.stage==TAP_PRESSED);
    assert(silence(&tap,400)==0 && tap.stage==TAP_PRESSED);
    assert(up(&tap,430)==menu && tap.stage==TAP_ARMED);
    assert(up(&tap,432)==0); /* can't repeat on another up */
    assert(down(&tap,460,1,menu,650,120)==0);
    assert(down(&tap,470,1,menu,690,120)==0); /* exact drift bound */
    assert(up(&tap,484)==menu);
    assert(down(&tap,502,1,menu,650,120)==0);
    assert(down(&tap,520,1,menu,691,120)==0);
    assert(down(&tap,545,1,menu,650,120)==0);
    assert(up(&tap,570)==0); /* drag inside same tile, backtracking cannot rearm */
    assert(down(&tap,605,1,menu,650,120)==0);
    assert(down(&tap,630,1,TP_BACK,650,120)==0);
    assert(up(&tap,670)==0);
    assert(down(&tap,695,1,menu,650,120)==0);
    assert(down(&tap,723,2,menu,650,120)==0);
    assert(down(&tap,753,1,menu,650,120)==0);
    assert(up(&tap,783)==0);
    assert(down(&tap,803,1,menu,650,120)==0);
    local_tap_cancel(&tap,820,1);
    assert(up(&tap,850)==0);
    assert(down(&tap,870,1,0,400,350)==0);
    assert(down(&tap,898,1,menu,650,120)==0);
    assert(up(&tap,950)==0);
    assert(down(&tap,1000,1,menu,650,120)==0);
    assert(up(&tap,1023)==0); /* no short bounce presses */
    assert(down(&tap,1050,1,menu,650,120)==0);
    assert(up(&tap,1800)==menu); /* maximum valid */
    assert(down(&tap,1900,1,menu,650,120)==0);
    assert(silence(&tap,2651)==0 && tap.stage==TAP_BLOCKED);
    assert(up(&tap,2690)==0);
    local_tap_cancel(&tap,UINT32_MAX-49,0);
    assert(silence(&tap,69)==0 && tap.stage==TAP_QUIET);
    assert(silence(&tap,70)==0 && tap.stage==TAP_ARMED);
    assert(down(&tap,UINT32_MAX-11,1,TP_BACK,680,450)==0);
    assert(up(&tap,12)==TP_BACK); /* 24 ms across rollover */
}

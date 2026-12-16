/* Synthetic open-drain traces, including every byte put on the wire. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
static unsigned pos, count, cycles;
static int clk=1, data=1, stuck, drive[512], value[512];
static void io_scl(int v){clk=v;}
static void io_sda(int v){data=v;}
static void pause_half(void){++cycles;}
static int read_scl(void){return clk && !stuck;}
static int read_sda(void)
{
    assert(clk && pos<count && data==drive[pos]);
    return value[pos++];
}
#include "stock5510_gt911_wire.h"
#include "stock5510_gt911_logic.h"
static void bit(int v,int r){assert(count<512); drive[count]=v; value[count++]=r;}
static void outgoing(unsigned v,int nack)
{
    for (int i=7;i>=0;--i) { int b=(v>>i)&1; bit(b,b); }
    bit(1,nack);
}
static void incoming(unsigned v,int last)
{
    for (int i=7;i>=0;--i) bit(1,(v>>i)&1);
    bit(last,last);
}
static void make_read(unsigned reg,const uint8_t *p,unsigned n)
{
    bit(1,1); outgoing(0xba,0); outgoing(0x81,0); outgoing(reg & 255,0);
    bit(1,1); outgoing(0xbb,0);
    for (unsigned i=0;i<n;++i) incoming(p[i],i+1==n);
    bit(1,1);
}
static void clear_ready(void)
{
    bit(1,1); outgoing(0xba,0); outgoing(0x81,0); outgoing(0x4e,0); outgoing(0,0); bit(1,1);
}
static void checked(void){assert(pos==count && clk && data); pos=count=0;}
static void protocol(void)
{
    GT911 d={0};
    GTFrame f={0};
    const uint8_t pid[4]={'9','1','1',0}, wrong[4]={'9','1','1','0'};
    uint8_t r=0;
    const uint8_t xy[4]={0xdf,1,0,3};
    assert(gt_frame(&d,&f)==GT_NOT_ARMED); checked();
    stuck=1; assert(gt_identify(&d)==GT_IO_ERR && cycles<=42); stuck=0; checked();
    bit(1,1); outgoing(0xba,1); bit(1,1);
    assert(gt_identify(&d)==GT_NO_ACK); checked();
    make_read(0x8140,pid,4); make_read(0x8140,wrong,4);
    assert(gt_identify(&d)==GT_WRONG_ID && !d.identified); checked();
    make_read(0x8140,pid,4); make_read(0x8140,pid,4);
    assert(gt_identify(&d)==GT_OK && d.identified); checked();
    r=1; make_read(0x814e,&r,1);
    assert(gt_frame(&d,&f)==GT_OK && !f.fresh && !f.count); checked();
    r=0x81; make_read(0x814e,&r,1); make_read(0x8150,xy,4); clear_ready();
    assert(gt_frame(&d,&f)==GT_OK && f.fresh && f.count==1 && f.raw_x==479 && f.raw_y==768); checked();
    r=0x80; make_read(0x814e,&r,1); clear_ready();
    assert(gt_frame(&d,&f)==GT_OK && f.fresh && !f.count); checked();
    r=0x82; make_read(0x814e,&r,1); clear_ready();
    assert(gt_frame(&d,&f)==GT_OK && f.fresh && f.count==2); checked();
    r=0x86; make_read(0x814e,&r,1);
    assert(gt_frame(&d,&f)==GT_BAD_FRAME && !f.fresh); checked();
    r=0x81; make_read(0x814e,&r,1); bit(1,1); outgoing(0xba,1); bit(1,1);
    assert(gt_frame(&d,&f)==GT_IO_ERR && !f.fresh); checked();
    r=0x81; make_read(0x814e,&r,1); make_read(0x8150,xy,4);
    bit(1,1); outgoing(0xba,0); outgoing(0x81,0); outgoing(0x4e,0); outgoing(0,1);
    assert(gt_frame(&d,&f)==GT_IO_ERR && !f.fresh); checked();
}
static void orientation(void)
{
    Point p;
    assert(gt_map(0,0,&p) && p.x==799 && p.y==0);
    assert(gt_map(0,1,&p) && p.x==799 && p.y==0);
    assert(gt_map(479,800,&p) && p.x==0 && p.y==479);
    assert(!gt_map(480,1,&p) && !gt_map(0,801,&p));
    Draw a={0};
    for (unsigned i=0;i<TARGET_COUNT;i++) {
        uint32_t time=100*i;
        Stroke s=gt_stroke(&a,time,1,1,spots[i].y,800-spots[i].x);
        assert(s.ink && !s.linked && s.new_hits==(1U<<i));
        s=gt_stroke(&a,time+40,1,1,spots[i].y+1,800-spots[i].x);
        assert(s.ink && s.linked && !s.new_hits);
        assert(!gt_stroke(&a,time+50,0,1,0,0).ink && a.down);
        assert(!gt_stroke(&a,time+60,1,0,0,0).ink && !a.down);
    }
    assert(a.hits==31);
    assert(!gt_stroke(&a,1000,1,1,CANVAS_TOP-1,400).ink);
    assert(gt_stroke(&a,UINT32_MAX-100,1,1,200,400).ink);
    assert(gt_stroke(&a,10,1,1,201,400).linked); /* wrapping tick */
    assert(!gt_stroke(&a,300,1,1,202,400).linked); /* stale */
    assert(!gt_stroke(&a,320,1,2,202,400).ink && !a.down); /* multitouch breaks stroke */
    assert(!gt_stroke(&a,350,1,1,202,400).linked);
    assert(!gt_stroke(&a,360,1,1,202,10).linked); /* a discontinuity is not a line */
    assert(!gt_stroke(&a,370,1,1,CANVAS_BOTTOM+1,400).ink && !a.down);
}
int main(void) {protocol(); orientation(); puts("GT911 synthetic exact wire/coords passed");}

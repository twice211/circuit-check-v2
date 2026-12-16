/* Scripted SDA traces assert every outgoing bit and every ACK/NACK choice.
 * Host-only synthetic test. No physical wires/network/serial. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
static unsigned pos, count, cycles;
static int clk=1, data=1, stuck, drive[4096], value[4096];
static void io_scl(int v){clk=v;}
static void io_sda(int v){data=v;}
static void pause_half(void){++cycles;}
static int read_scl(void){return clk && !stuck;}
static int read_sda(void)
{
    assert(clk && pos<count && data==drive[pos]);
    return value[pos++];
}
#include "touch_wire.h"
static void bit(int v,int r){assert(count<4096); drive[count]=v; value[count++]=r;}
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
static void script_reg(unsigned addr,unsigned reg,const uint8_t *p,unsigned len)
{
    bit(1,1); outgoing(addr*2,0); outgoing(reg>>8,0); outgoing(reg,0);
    bit(1,1); outgoing(addr*2+1,0);
    for (unsigned i=0;i<len;++i) incoming(p[i],i+1==len);
    bit(1,1);
}
static void no_device(unsigned addr){ bit(1,1); outgoing(addr*2,1); bit(1,1); }
static void ack_report(unsigned addr)
{
    bit(1,1); outgoing(addr*2,0); outgoing(0x81,0); outgoing(0x4e,0);
    outgoing(0,0); bit(1,1);
}
static void checked(void){assert(pos==count && clk && data); pos=count=0;}
static void test_wire(void)
{
    Device dev = {0};
    static const uint8_t *ids[] = {(const uint8_t*)"911",(const uint8_t*)"9147",
                                   (const uint8_t*)"1158",(const uint8_t*)"9271"};
    uint8_t status; unsigned rx,ry;
    assert(sample(&dev,&status,&rx,&ry)==BUS_UNKNOWN_ID); checked();
    stuck=1; assert(identify(&dev)==BUS_FAULT && cycles<50); stuck=0; checked();
    no_device(0x14); no_device(0x5d);
    assert(identify(&dev)==BUS_NO_DEVICE && !dev.ready); checked();
    script_reg(0x14,0x8140,(const uint8_t*)"xxxx",4);
    assert(identify(&dev)==BUS_UNKNOWN_ID && !dev.ready); checked();
    script_reg(0x14,0x8140,ids[0],4); script_reg(0x14,0x8140,ids[1],4);
    assert(identify(&dev)==BUS_FAULT && !dev.ready); checked();
    for (int k=0;k<4;k++) {
        unsigned a = k%2 ? 0x5d : 0x14;
        if(k%2) no_device(0x14);
        for(int j=0;j<2;j++) script_reg(a,0x8140,ids[k],4);
        assert(identify(&dev)==BUS_OK && dev.ready && dev.addr==a); checked();
        uint8_t report=1, xy[]={0xdf,1,0x1f,3};
        script_reg(a,0x814e,&report,1);
        assert(sample(&dev,&status,&rx,&ry)==BUS_OK && status==1); checked();
        report=0x81;
        script_reg(a,0x814e,&report,1); script_reg(a,0x8150,xy,4); ack_report(a);
        assert(sample(&dev,&status,&rx,&ry)==BUS_OK && rx==479 && ry==799); checked();
        report=0x80;
        script_reg(a,0x814e,&report,1); ack_report(a);
        assert(sample(&dev,&status,&rx,&ry)==BUS_OK && status==0x80); checked();
        report=0x8f;
        script_reg(a,0x814e,&report,1);
        assert(sample(&dev,&status,&rx,&ry)==BUS_BAD_FRAME); checked();
    }
}
static void test_gate(void)
{
    Gate g={0};
    for (unsigned j=0;j<3000;j++) assert(!gate_step(&g,j,1));
    assert(!gate_step(&g,3000,0) && !gate_step(&g,3100,0));
    assert(!gate_step(&g,3200,1) && !gate_step(&g,4500,3) && g.stage==0);
    uint32_t start=UINT32_MAX-200;
    for (unsigned j=0;j<1450;++j)
        assert(!gate_step(&g,start+j,j>=150 && j<1400));
    assert(gate_step(&g,start+1450,0)); assert(!gate_step(&g,start+1451,0));
    assert(panel_ok(0x5510,800,480) && panel_ok(0x9806,800,480));
    assert(!panel_ok(0x5510,480,800) && !panel_ok(0x1963,800,480));
}
static void test_finger(void)
{
    Finger f={0};
    for (unsigned k=0;k<5;k++) {
        unsigned x=target_xy[k][0],y=target_xy[k][1],t=k*500;
        assert(finger_sample(&f,t,1,1,y,799-x)==T_DOWN);
        assert(f.x==x && f.y==y && f.target==k+1);
        assert(finger_sample(&f,t+20,1,1,y,799-x)==T_NONE);
        assert(finger_sample(&f,t+45,1,0,0,0)==T_TAP);
        assert(finger_sample(&f,t+60,1,0,0,0)==T_NONE);
    }
    assert(f.seen==31); f.seen=0;
    uint32_t t=UINT32_MAX-450;
    assert(finger_sample(&f,t,1,1,240,399)==T_DOWN);
    for(unsigned k=1;k<10;k++)
        assert(finger_sample(&f,t+k*100,1,1,240,399)==(k==7?T_HOLD:T_NONE));
    assert(finger_sample(&f,t+1000,1,0,0,0)==T_UP && !f.seen);
    assert(finger_sample(&f,2000,1,1,0,799)==T_DOWN && f.x==0 && f.y==0);
    assert(finger_sample(&f,2020,1,1,479,0)==T_MOVE && f.x==799 && f.y==479);
    assert(finger_sample(&f,2040,1,0,0,0)==T_UP);
    assert(finger_sample(&f,2100,1,1,240,399)==T_DOWN);
    assert(finger_sample(&f,2130,1,2,0,0)==T_CANCEL);
    assert(finger_sample(&f,2140,1,1,240,399)==T_NONE);
    assert(finger_sample(&f,2150,1,0,0,0)==T_NONE);
    assert(finger_sample(&f,2200,1,1,480,800)==T_CANCEL);
    assert(finger_sample(&f,2230,1,0,0,0)==T_NONE);
    assert(finger_sample(&f,2300,1,1,240,399)==T_DOWN);
    assert(finger_sample(&f,2551,0,0,0,0)==T_LOST);
    assert(finger_sample(&f,2560,1,0,0,0)==T_NONE && !f.seen);
}
int main(void){test_gate(); test_wire(); test_finger(); puts("synthetic touch tests passed");}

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
#include "stock5510_id_wire.h"
#include "stock5510_id_gate.h"
#ifdef EXPECT_STOCK5510_ALT
enum { EXPECT_TX=0xba, EXPECT_RX=0xbb };
#else
enum { EXPECT_TX=0x28, EXPECT_RX=0x29 };
#endif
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
static void make_read(const uint8_t p[4])
{
    bit(1,1); outgoing(EXPECT_TX,0); outgoing(0x81,0); outgoing(0x40,0);
    bit(1,1); outgoing(EXPECT_RX,0);
    for (unsigned i=0;i<4;++i) incoming(p[i],i==3);
    bit(1,1);
}
static void no_device(void){ bit(1,1); outgoing(EXPECT_TX,1); bit(1,1); }
static void checked(void){assert(pos==count && clk && data); pos=count=0;}
static void test_wire(void)
{
    uint8_t first[4], second[4];
    const uint8_t arbitrary[]={0,255,1,0x7f}, known[]={'9','1','1',0};
    const enum IdResult e[]={ID_OK,ID_MISMATCH};
    stuck=1; assert(read_id_pair(first,second)==ID_IO_ERR && cycles<=42);
    stuck=0; checked();
    bit(1,0); assert(read_id_pair(first,second)==ID_IO_ERR); checked();
    no_device(); assert(read_id_pair(first,second)==ID_NO_ACK); checked();
    make_read(known); no_device(); assert(read_id_pair(first,second)==ID_IO_ERR); checked();
    bit(1,1); outgoing(EXPECT_TX,0); outgoing(0x81,1);
    assert(read_id_pair(first,second)==ID_IO_ERR); checked();
    bit(1,1); bit(EXPECT_TX >> 7, !(EXPECT_TX >> 7)); /* collide on first address bit */
    assert(read_id_pair(first,second)==ID_IO_ERR); checked();
    for (int k=0;k<2;k++) {
        make_read(arbitrary); make_read(k ? known : arbitrary);
        assert(read_id_pair(first,second)==e[k]); checked();
        assert(!memcmp(first,arbitrary,4) && !memcmp(second,k?known:arbitrary,4));
    }
    make_read(known); make_read(known);
    assert(read_id_pair(first,second)==ID_OK); checked();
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
    assert(panel_ok(0x5510,800,480));
    assert(!panel_ok(0x5510,480,800) && !panel_ok(0x9806,800,480));
    assert(!panel_ok(0x5510,799,480) && !panel_ok(0x5510,800,479));
}
int main(void){test_gate(); test_wire(); puts("stock 5510 ID gate and exact synthetic wire traces passed");}

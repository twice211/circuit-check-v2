/* Fixed 0x5d, verified 911\0; no strap, reset or configuration operations. */
#ifndef CC_STOCK5510_GT911_WIRE_H
#define CC_STOCK5510_GT911_WIRE_H
#include <stdint.h>
#include <string.h>
enum GTResult { GT_OK, GT_NO_ACK, GT_IO_ERR, GT_WRONG_ID, GT_BAD_FRAME, GT_NOT_ARMED };
typedef struct { unsigned identified; } GT911;
typedef struct { unsigned fresh, count, raw_x, raw_y; } GTFrame;
static int raise_scl(void)
{
    io_scl(1);
    for (unsigned wait = 0; wait < 40; ++wait) {
        pause_half();
#ifdef CC_GT911_IN_TIME
        if (!CC_GT911_IN_TIME()) return 0;
#endif
        if (read_scl()) return 1;
    }
    return 0;
}
static int begin_bits(void)
{
    io_sda(1);
    pause_half();
    if (!raise_scl() || !read_sda()) return 0;
    io_sda(0); pause_half(); io_scl(0); pause_half();
    return 1;
}
static enum GTResult finish_bits(enum GTResult result)
{
    if (result == GT_IO_ERR) {
        /* Never hold the bus or pulse a stuck line for recovery. */
        io_sda(1); io_scl(1); return GT_IO_ERR;
    }
    io_sda(0); pause_half();
    int ready = raise_scl();
    io_sda(1); pause_half();
    return ready && read_sda() ? result : GT_IO_ERR;
}
/* Both reads and writes sample each released bit. Abort a collision. */
static int exchange_bit(int bit, int sample)
{
    io_sda(bit); pause_half();
    if (!raise_scl()) return -1;
    int value = read_sda();
    if (!sample && value != bit) return -1;
    io_scl(0); pause_half();
    return value;
}
static enum GTResult write_octet(unsigned value, int first)
{
    for (unsigned mask = 128; mask; mask >>= 1)
        if (exchange_bit(!!(mask & value), 0) < 0) return GT_IO_ERR;
    int ack = exchange_bit(1, 1);
    if (ack == 0) return GT_OK;
    return ack == 1 && first ? GT_NO_ACK : GT_IO_ERR;
}
static int read_octet(uint8_t *out, int last)
{
    unsigned v = 0;
    for (unsigned i = 0; i < 8; ++i) {
        int b = exchange_bit(1, 1);
        if (b < 0) return 0;
        v = 2 * v + (unsigned)b;
    }
    if (exchange_bit(last, 0) < 0) return 0;
    *out = (uint8_t)v;
    return 1;
}


static enum GTResult gt_read(unsigned reg, uint8_t *data, unsigned count)
{
    if (!begin_bits()) return GT_IO_ERR;
    enum GTResult r = write_octet(0xba, 1);
    if (r != GT_OK) return finish_bits(r);
    if (write_octet(reg >> 8, 0) != GT_OK || write_octet(reg & 255, 0) != GT_OK)
        return finish_bits(GT_IO_ERR);
    if (!begin_bits() || write_octet(0xbb, 0) != GT_OK) return finish_bits(GT_IO_ERR);
    for (unsigned i=0; i<count; ++i)
        if (!read_octet(data+i, i+1 == count)) return finish_bits(GT_IO_ERR);
    return finish_bits(GT_OK);
}
static enum GTResult gt_identify(GT911 *dev)
{
    static const uint8_t known[4]={'9','1','1',0};
    uint8_t one[4], two[4];
    dev->identified=0;
    enum GTResult r = gt_read(0x8140, one, 4);
    if (r != GT_OK) return r;
    if (memcmp(one,known,4)) return GT_WRONG_ID;
    r = gt_read(0x8140, two, 4);
    if (r != GT_OK) return r;
    if (memcmp(two,known,4)) return GT_WRONG_ID;
    dev->identified=1;
    return GT_OK;
}
static enum GTResult gt_clear_ready(void)
{
    /* Exactly one data write is allowed: 0 to 0x814e after a ready report. */
    if (!begin_bits()) return GT_IO_ERR;
    const uint8_t b[4]={0xba,0x81,0x4e,0};
    for (unsigned i=0; i<4; ++i)
        if (write_octet(b[i],0) != GT_OK) return finish_bits(GT_IO_ERR);
    return finish_bits(GT_OK);
}
static enum GTResult gt_frame(GT911 *dev, GTFrame *f)
{
    *f=(GTFrame){0};
    if (!dev->identified) return GT_NOT_ARMED;
    uint8_t raw;
    if (gt_read(0x814e,&raw,1) != GT_OK) return GT_IO_ERR;
    if (!(raw & 128U)) return GT_OK;
    const unsigned n=raw & 15U;
    if (n>5) return GT_BAD_FRAME;
    unsigned x=0, y=0;
    if (n==1) {
        uint8_t xy[4];
        if (gt_read(0x8150,xy,4) != GT_OK) return GT_IO_ERR;
        x=xy[0]+256U*xy[1]; y=xy[2]+256U*xy[3];
    }
    if (gt_clear_ready() != GT_OK) return GT_IO_ERR;
    *f=(GTFrame){1,n,x,y};
    return GT_OK;
}
#endif

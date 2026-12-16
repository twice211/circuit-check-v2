/* Open-drain, dedicated two-wire transactions for the MD0430 profile.
 * io_scl/io_sda: 1 releases the wire, 0 sinks it. No push-pull highs.
 * Caller must check idle levels before entering and disable pins when done. */
#ifndef CC_TOUCH_WIRE_H
#define CC_TOUCH_WIRE_H
#include <stdint.h>
#include <string.h>
#include "touch_logic.h"

enum Bus { BUS_OK, BUS_NO_DEVICE, BUS_FAULT, BUS_UNKNOWN_ID, BUS_BAD_FRAME };
static int raise_scl(void)
{
    io_scl(1);
    for (unsigned wait = 0; wait < 40; ++wait) {
        pause_half();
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
static enum Bus finish_bits(enum Bus result)
{
    if (result == BUS_FAULT) {
        /* Never hold the bus or pulse a stuck line for recovery. */
        io_sda(1); io_scl(1); return BUS_FAULT;
    }
    io_sda(0); pause_half();
    int ready = raise_scl();
    io_sda(1); pause_half();
    return ready && read_sda() ? result : BUS_FAULT;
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
static enum Bus write_octet(unsigned value, int first)
{
    for (unsigned mask = 128; mask; mask >>= 1)
        if (exchange_bit(!!(mask & value), 0) < 0) return BUS_FAULT;
    int ack = exchange_bit(1, 1);
    if (ack == 0) return BUS_OK;
    return ack == 1 && first ? BUS_NO_DEVICE : BUS_FAULT;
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
static enum Bus select_reg(unsigned addr, unsigned reg)
{
    if (!begin_bits()) return BUS_FAULT;
    enum Bus status = write_octet(addr << 1, 1);
    if (status != BUS_OK) return status;
    if (write_octet(reg >> 8, 0) != BUS_OK) return BUS_FAULT;
    return write_octet(reg & 255, 0);
}
static enum Bus get_reg(unsigned addr, unsigned reg, uint8_t *p, unsigned count)
{
    enum Bus r = select_reg(addr, reg);
    if (r != BUS_OK) return finish_bits(r);
    if (!begin_bits() || write_octet((addr << 1) | 1, 0) != BUS_OK)
        return finish_bits(BUS_FAULT);
    for (unsigned i = 0; i < count; ++i)
        if (!read_octet(p+i, i + 1 == count)) return finish_bits(BUS_FAULT);
    return finish_bits(BUS_OK);
}

typedef struct { uint8_t addr, id[5], ready; } Device;
static enum Bus identify(Device *dev)
{
    memset(dev, 0, sizeof *dev);
    dev->addr = 0x14;
    enum Bus result = get_reg(dev->addr, 0x8140, dev->id, 4);
    /* Only a clean NACK to the initial address permits the second strap. */
    if (result == BUS_NO_DEVICE) {
        dev->addr = 0x5d;
        result = get_reg(dev->addr, 0x8140, dev->id, 4);
    }
    if (result != BUS_OK) return result;
    uint8_t confirm[4];
    if (!product_ok(dev->id)) return BUS_UNKNOWN_ID;
    if (get_reg(dev->addr, 0x8140, confirm, 4) != BUS_OK ||
        memcmp(dev->id, confirm, 4)) return BUS_FAULT;
    dev->ready = 1;
    return BUS_OK;
}
/* The sole data write: acknowledge consumption of one ready report.
 * No reset, firmware, configuration, interrupt, or address-strap changes. */
static enum Bus sample(Device *dev, uint8_t *status, unsigned *rx, unsigned *ry)
{
    if (!dev->ready) return BUS_UNKNOWN_ID;
    *rx = *ry = 0;
    if (get_reg(dev->addr, 0x814e, status, 1) != BUS_OK) return BUS_FAULT;
    if (!(*status & 128)) return BUS_OK;
    unsigned n = *status & 15;
    if (n > (!memcmp(dev->id, "9271", 4) ? 10U : 5U)) return BUS_BAD_FRAME;
    if (n == 1) {
        uint8_t xy[4];
        if (get_reg(dev->addr, 0x8150, xy, 4) != BUS_OK) return BUS_FAULT;
        *rx = xy[0] + 256U * xy[1]; *ry = xy[2] + 256U * xy[3];
    }
    enum Bus ack = select_reg(dev->addr, 0x814e);
    if (ack == BUS_OK) ack = write_octet(0, 0);
    return finish_bits(ack);
}
#endif

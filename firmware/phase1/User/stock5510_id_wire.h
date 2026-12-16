/* Single-purpose Goodix PID probe for the supplied stock 5510 firmware mapping.
 * io_scl/io_sda: 1 releases the wire, 0 sinks. No reset/INT/config access. */
#ifndef CC_STOCK5510_ID_WIRE_H
#define CC_STOCK5510_ID_WIRE_H
#include <stdint.h>
#include <string.h>
enum IdResult { ID_OK, ID_NO_ACK, ID_IO_ERR, ID_MISMATCH };
#if defined(CC_STOCK5510_PROBE_5D)
enum { ID_ADDR7 = 0x5d };
#define STOCK5510_ADDRESS_TEXT "0x5D"
#else
enum { ID_ADDR7 = 0x14 };
#define STOCK5510_ADDRESS_TEXT "0x14"
#endif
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
static enum IdResult finish_bits(enum IdResult result)
{
    if (result == ID_IO_ERR) {
        /* Never hold the bus or pulse a stuck line for recovery. */
        io_sda(1); io_scl(1); return ID_IO_ERR;
    }
    io_sda(0); pause_half();
    int ready = raise_scl();
    io_sda(1); pause_half();
    return ready && read_sda() ? result : ID_IO_ERR;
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
static enum IdResult write_octet(unsigned value, int first)
{
    for (unsigned mask = 128; mask; mask >>= 1)
        if (exchange_bit(!!(mask & value), 0) < 0) return ID_IO_ERR;
    int ack = exchange_bit(1, 1);
    if (ack == 0) return ID_OK;
    return ack == 1 && first ? ID_NO_ACK : ID_IO_ERR;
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

static enum IdResult read_id_once(uint8_t id[4])
{
    if (!begin_bits()) return ID_IO_ERR;
    enum IdResult r = write_octet(ID_ADDR7 << 1, 1); /* write pointer only */
    if (r != ID_OK) return finish_bits(r);
    if (write_octet(0x81, 0) != ID_OK || write_octet(0x40, 0) != ID_OK)
        return finish_bits(ID_IO_ERR);
    if (!begin_bits() || write_octet((ID_ADDR7 << 1) | 1, 0) != ID_OK)
        return finish_bits(ID_IO_ERR);
    for (unsigned i = 0; i < 4; ++i)
        if (!read_octet(id+i, i == 3)) return finish_bits(ID_IO_ERR);
    return finish_bits(ID_OK);
}
static enum IdResult read_id_pair(uint8_t id[4], uint8_t confirm[4])
{
    enum IdResult r = read_id_once(id);
    if (r != ID_OK) return r;
    r = read_id_once(confirm);
    if (r != ID_OK) return r == ID_NO_ACK ? ID_IO_ERR : r;
    return memcmp(id, confirm, 4) == 0 ? ID_OK : ID_MISMATCH;
}
#endif

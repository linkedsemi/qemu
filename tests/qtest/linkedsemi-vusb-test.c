/*
 * QTests for the Linkedsemi Virtual_USB register mailbox (CMU910PIX).
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 */

#include "qemu/osdep.h"
#include "qemu/bitops.h"
#include "libqtest.h"

/*
 * Two instances live on the linkedsemi_c machine; addresses and PLIC lines
 * mirror hw/riscv/linkedsemi_c.c and the UM interrupt table (p.35).
 */
#define VUSB0_BASE          0x0000000096012000ULL
#define VUSB1_BASE          0x0000000096013000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define VUSB0_IRQ           179
#define VUSB1_IRQ           178

/* Register offsets (UM 3.36, p.4259-4266) */
#define R_USBCMD            0x080
#define R_USBSTS            0x084
#define R_FRINDEX           0x08c
#define R_PERIODICLISTBASE  0x094
#define R_MFINDEX           0x1a0
#define R_FIFO_CTRL         0x200
#define R_CLKDIV            0x204
#define R_RDATA1            0x208
#define R_RDATA0            0x20c
#define R_DOORBELL(n)       (0x130 + 4 * (n))
/* vHub port block: CPU side only, published at 0xc80-0xc90 (UM p.4266) */
#define R_PORTSC            0x480
#define R_PORTPMSC          0x484
#define R_PORTLI            0x488
#define R_PORTLPMC          0x48c
#define R_PORT_DOORBELL     0x490
/* Writing MIRROR + N publishes the value the host reads at N */
#define MIRROR              0x800


/* fifo_ctrl bits */
#define CTRL_READ_DATA_SEL  BIT(0)
#define CTRL_DATAIN_EN      BIT(1)
#define CTRL_DATAIN_CLR     BIT(2)
#define CTRL_DATAIN_RAW     BIT(3)
#define CTRL_OVERRUN_EN     BIT(4)
#define CTRL_OVERRUN_CLR    BIT(5)
#define CTRL_OVERRUN_RAW    BIT(6)
#define CTRL_TIME_COUNT_EN  BIT(7)
#define CTRL_COUNT_CLR      BIT(8)
#define CTRL_INDEX(v)       (((v) >> 9) & 0x3f)
#define CTRL_THRES(n)       (((n) & 0x3f) << 15)

/* recode_rdata1: pwrite in bit 0, the byte offset in paddr[9:1] */
#define RDATA1_ADDR(v)      (((v) >> 1) & 0x1ff)
#define RDATA1_PWRITE(v)    ((v) & BIT(0))

/* Hardware record FIFO depth, confirmed by the chip designer */
#define FIFO_DEPTH          32

/* One USB 2.0 microframe */
#define MICROFRAME_NS       125000

static QTestState *vusb_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

static uint32_t vusb_read(QTestState *qts, uint64_t base, unsigned int offset)
{
    return qtest_readl(qts, base + offset);
}

static void vusb_write(QTestState *qts, uint64_t base, unsigned int offset,
                       uint32_t value)
{
    qtest_writel(qts, base + offset, value);
}

static uint32_t plic_pending(QTestState *qts, int irq)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32));
}

static void assert_plic_irq(QTestState *qts, int irq)
{
    g_assert_cmphex(plic_pending(qts, irq) & BIT(irq % 32), ==, BIT(irq % 32));
}

/* A host register write: it must land in the record FIFO. */
static void host_write(QTestState *qts, uint64_t base, unsigned int offset,
                       uint32_t value)
{
    vusb_write(qts, base, offset, value);
}

static uint32_t fifo_ctrl(QTestState *qts, uint64_t base)
{
    return vusb_read(qts, base, R_FIFO_CTRL);
}

static unsigned int fifo_level(QTestState *qts, uint64_t base)
{
    return CTRL_INDEX(fifo_ctrl(qts, base));
}

/* Both instances reset to zero and raise no interrupt. */
static void test_reset_values(void)
{
    static const uint64_t bases[] = { VUSB0_BASE, VUSB1_BASE };
    size_t i;

    QTestState *qts = vusb_qtest_init();

    for (i = 0; i < ARRAY_SIZE(bases); i++) {
        uint64_t base = bases[i];

        g_assert_cmphex(vusb_read(qts, base, R_FIFO_CTRL), ==, 0);
        g_assert_cmphex(vusb_read(qts, base, R_CLKDIV), ==, 0);
        g_assert_cmphex(vusb_read(qts, base, R_RDATA1), ==, 0);
        g_assert_cmphex(vusb_read(qts, base, R_RDATA0), ==, 0);
        g_assert_cmphex(vusb_read(qts, base, R_USBCMD), ==, 0);
        g_assert_cmphex(vusb_read(qts, base, R_USBSTS), ==, 0);
        /* the mirror window reads back the same zeroes */
        g_assert_cmphex(vusb_read(qts, base, MIRROR + R_USBSTS), ==, 0);
    }

    g_assert_cmphex(plic_pending(qts, VUSB0_IRQ) & BIT(VUSB0_IRQ % 32), ==, 0);
    g_assert_cmphex(plic_pending(qts, VUSB1_IRQ) & BIT(VUSB1_IRQ % 32), ==, 0);

    qtest_quit(qts);
}

/*
 * The CPU write port is plain storage shared with the host view: writing
 * MIRROR + N makes the value visible at N, and neither side records anything.
 */
static void test_cpu_write_port(void)
{
    QTestState *qts = vusb_qtest_init();

    vusb_write(qts, VUSB0_BASE, MIRROR + R_USBSTS, 0xdead0001);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_USBSTS), ==, 0xdead0001);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, MIRROR + R_USBSTS), ==,
                    0xdead0001);

    /* one register file, two views: both windows see the same word */
    vusb_write(qts, VUSB0_BASE, MIRROR + R_USBCMD, 0x00000005);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_USBCMD), ==, 0x5);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, MIRROR + R_USBCMD), ==, 0x5);

    /* mirror traffic must not produce a single record */
    g_assert_cmpuint(fifo_level(qts, VUSB0_BASE), ==, 0);

    qtest_quit(qts);
}

/*
 * Every host write in the low window becomes one record: the level counter
 * goes up, datain_intr_raw latches and the line reaches the PLIC.
 */
static void test_host_write_recorded(void)
{
    QTestState *qts = vusb_qtest_init();
    uint32_t ctrl;

    vusb_write(qts, VUSB0_BASE, R_FIFO_CTRL, CTRL_DATAIN_EN);
    host_write(qts, VUSB0_BASE, R_USBSTS, 0x12345678);

    /*
     * A host write is only recorded, it never reaches the register file:
     * the register still reads back its reset value.
     */
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_USBSTS), ==, 0);

    ctrl = fifo_ctrl(qts, VUSB0_BASE);
    g_assert_cmpuint(CTRL_INDEX(ctrl), ==, 1);
    g_assert_cmphex(ctrl & CTRL_DATAIN_RAW, ==, CTRL_DATAIN_RAW);
    assert_plic_irq(qts, VUSB0_IRQ);

    /* the head of the FIFO is {byte offset, pwrite = 1} */
    g_assert_cmphex(RDATA1_ADDR(vusb_read(qts, VUSB0_BASE, R_RDATA1)), ==,
                    R_USBSTS);
    g_assert_cmphex(RDATA1_PWRITE(vusb_read(qts, VUSB0_BASE, R_RDATA1)), ==,
                    BIT(0));
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_RDATA0), ==, 0x12345678);

    qtest_quit(qts);
}

/* Records come back in the order the host wrote them. */
static void test_record_order(void)
{
    static const struct {
        unsigned int offset;
        uint32_t value;
    } writes[] = {
        { 0x080, 0xaaaaaaaa },
        { 0x094, 0xbbbbbbbb },
        { 0x130, 0xcccccccc },
    };
    size_t i;

    QTestState *qts = vusb_qtest_init();

    for (i = 0; i < ARRAY_SIZE(writes); i++) {
        host_write(qts, VUSB0_BASE, writes[i].offset, writes[i].value);
    }

    for (i = 0; i < ARRAY_SIZE(writes); i++) {
        g_assert_cmphex(RDATA1_ADDR(vusb_read(qts, VUSB0_BASE, R_RDATA1)), ==,
                        writes[i].offset);
        g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_RDATA0), ==,
                        writes[i].value);
    }

    g_assert_cmpuint(fifo_level(qts, VUSB0_BASE), ==, 0);

    qtest_quit(qts);
}

/*
 * The FIFO holds 32 records: the 33rd is dropped, the oldest ones survive and
 * the overrun flag latches until it is cleared.
 */
static void test_overrun_drops_newest(void)
{
    QTestState *qts = vusb_qtest_init();
    uint32_t ctrl;
    int i;

    for (i = 1; i <= FIFO_DEPTH; i++) {
        host_write(qts, VUSB0_BASE, R_USBCMD, i);
    }

    ctrl = fifo_ctrl(qts, VUSB0_BASE);
    g_assert_cmpuint(CTRL_INDEX(ctrl), ==, FIFO_DEPTH);
    g_assert_cmphex(ctrl & CTRL_OVERRUN_RAW, ==, 0);

    host_write(qts, VUSB0_BASE, R_USBCMD, 0xffffffff);

    ctrl = fifo_ctrl(qts, VUSB0_BASE);
    g_assert_cmpuint(CTRL_INDEX(ctrl), ==, FIFO_DEPTH);
    g_assert_cmphex(ctrl & CTRL_OVERRUN_RAW, ==, CTRL_OVERRUN_RAW);

    /* the head is still the first write, not the one that overflowed */
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_RDATA0), ==, 1);

    vusb_write(qts, VUSB0_BASE, R_FIFO_CTRL, CTRL_OVERRUN_CLR);
    g_assert_cmphex(fifo_ctrl(qts, VUSB0_BASE) & CTRL_OVERRUN_RAW, ==, 0);

    qtest_quit(qts);
}

/* recode_rdata0/1 are read only. */
static void test_rdata_read_only(void)
{
    QTestState *qts = vusb_qtest_init();

    vusb_write(qts, VUSB0_BASE, R_RDATA1, 0xffffffff);
    vusb_write(qts, VUSB0_BASE, R_RDATA0, 0xffffffff);

    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_RDATA1), ==, 0);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_RDATA0), ==, 0);
    g_assert_cmpuint(fifo_level(qts, VUSB0_BASE), ==, 0);

    qtest_quit(qts);
}

/*
 * The vendor private block (0x200-0x20c) has no mirror: the host side stops at
 * 0x1ff and the manual only describes a mirror for the xHCI register set.
 */
static void test_private_regs_have_no_mirror(void)
{
    QTestState *qts = vusb_qtest_init();

    /* fifo_ctrl is reachable at 0x200 only */
    vusb_write(qts, VUSB0_BASE, R_FIFO_CTRL, CTRL_DATAIN_EN);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_FIFO_CTRL) & CTRL_DATAIN_EN,
                    ==, CTRL_DATAIN_EN);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, MIRROR + R_FIFO_CTRL), ==, 0);

    /* a write through the mirror must not land in clkdiv */
    vusb_write(qts, VUSB0_BASE, MIRROR + R_CLKDIV, 0xdeadbeef);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_CLKDIV), ==, 0);

    /* and reading the rdata0 mirror must not drain the queue */
    host_write(qts, VUSB0_BASE, R_USBSTS, 0x5a5a5a5a);
    g_assert_cmpuint(fifo_level(qts, VUSB0_BASE), ==, 1);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, MIRROR + R_RDATA0), ==, 0);
    g_assert_cmpuint(fifo_level(qts, VUSB0_BASE), ==, 1);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_RDATA0), ==, 0x5a5a5a5a);

    qtest_quit(qts);
}

/*
 * The vHub port block (0x480-0x490) is plain storage that the CPU publishes at
 * 0xc80-0xc90 and the host reads back at the manual offset.  The host has no
 * write path to it: a record address is only paddr[9:1] and 0x480 does not fit,
 * so a write at the plain offset must not stick.
 * CMU910 UM V0.6 §3.36.2.48-3.36.2.52
 */
static void test_port_block_cpu_only(void)
{
    static const unsigned int regs[] = {
        R_PORTSC, R_PORTPMSC, R_PORTLI, R_PORTLPMC, R_PORT_DOORBELL,
    };
    QTestState *qts = vusb_qtest_init();
    size_t i;

    for (i = 0; i < ARRAY_SIZE(regs); i++) {
        uint32_t val = 0x5a5a0000 + regs[i];

        /* CPU publishes through 0xc80 + N, the host reads it at 0x480 + N */
        vusb_write(qts, VUSB0_BASE, MIRROR + regs[i], val);
        g_assert_cmphex(vusb_read(qts, VUSB0_BASE, regs[i]), ==, val);
        g_assert_cmphex(vusb_read(qts, VUSB0_BASE, MIRROR + regs[i]), ==, val);

        /* the manual offset is read only for the host: a write there is lost */
        vusb_write(qts, VUSB0_BASE, regs[i], ~val);
        g_assert_cmphex(vusb_read(qts, VUSB0_BASE, regs[i]), ==, val);
        g_assert_cmphex(vusb_read(qts, VUSB0_BASE, MIRROR + regs[i]), ==, val);
    }

    /* the port block must not alias the xHCI register set */
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_USBCMD), ==, 0);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_USBSTS), ==, 0);

    /* none of it is a host register write, so the record FIFO stays empty */
    g_assert_cmpuint(fifo_level(qts, VUSB0_BASE), ==, 0);
    g_assert_cmphex(fifo_ctrl(qts, VUSB0_BASE) & CTRL_DATAIN_RAW, ==, 0);

    qtest_quit(qts);
}

/*
 * s_time_count_en (fifo_ctrl[7]) gates the micro-frame counter behind FRINDEX
 * and MFINDEX: clearing it freezes the counter, count_num_clr restarts it.
 */
static void test_time_count_en_gates_counter(void)
{
    QTestState *qts = vusb_qtest_init();

    /* disabled out of reset: nothing moves */
    qtest_clock_step(qts, 100 * MICROFRAME_NS);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_FRINDEX), ==, 0);
    g_assert_cmphex(vusb_read(qts, VUSB0_BASE, R_MFINDEX), ==, 0);

    /* enable, then three micro-frames -> three ticks on both views */
    vusb_write(qts, VUSB0_BASE, R_FIFO_CTRL, CTRL_TIME_COUNT_EN);
    qtest_clock_step(qts, 3 * MICROFRAME_NS);
    g_assert_cmpuint(vusb_read(qts, VUSB0_BASE, R_FRINDEX), ==, 3);
    g_assert_cmpuint(vusb_read(qts, VUSB0_BASE, R_MFINDEX), ==, 3);

    /* clearing the bit freezes it where it stands */
    vusb_write(qts, VUSB0_BASE, R_FIFO_CTRL, 0);
    qtest_clock_step(qts, 100 * MICROFRAME_NS);
    g_assert_cmpuint(vusb_read(qts, VUSB0_BASE, R_FRINDEX), ==, 3);

    /* count_num_clr restarts it from zero */
    vusb_write(qts, VUSB0_BASE, R_FIFO_CTRL,
               CTRL_TIME_COUNT_EN | CTRL_COUNT_CLR);
    g_assert_cmpuint(vusb_read(qts, VUSB0_BASE, R_FRINDEX), ==, 0);

    qtest_quit(qts);
}

/* No interrupt while datain_intr_en is clear, even though raw latches. */
static void test_irq_gated_by_enable(void)
{
    QTestState *qts = vusb_qtest_init();

    host_write(qts, VUSB0_BASE, R_USBCMD, 0x1);

    g_assert_cmphex(fifo_ctrl(qts, VUSB0_BASE) & CTRL_DATAIN_RAW, ==,
                    CTRL_DATAIN_RAW);
    g_assert_cmphex(plic_pending(qts, VUSB0_IRQ) & BIT(VUSB0_IRQ % 32), ==, 0);

    qtest_quit(qts);
}

/* The two instances have their own FIFO, interrupts and counters. */
static void test_instances_independent(void)
{
    QTestState *qts = vusb_qtest_init();

    vusb_write(qts, VUSB1_BASE, R_FIFO_CTRL, CTRL_DATAIN_EN);
    host_write(qts, VUSB1_BASE, R_USBSTS, 0x11);

    g_assert_cmpuint(fifo_level(qts, VUSB1_BASE), ==, 1);
    g_assert_cmpuint(fifo_level(qts, VUSB0_BASE), ==, 0);
    assert_plic_irq(qts, VUSB1_IRQ);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-vusb/reset-values", test_reset_values);
    qtest_add_func("/riscv/linkedsemi-vusb/cpu-write-port",
                   test_cpu_write_port);
    qtest_add_func("/riscv/linkedsemi-vusb/host-write-recorded",
                   test_host_write_recorded);
    qtest_add_func("/riscv/linkedsemi-vusb/record-order", test_record_order);
    qtest_add_func("/riscv/linkedsemi-vusb/overrun-drops-newest",
                   test_overrun_drops_newest);
    qtest_add_func("/riscv/linkedsemi-vusb/rdata-read-only",
                   test_rdata_read_only);
    qtest_add_func("/riscv/linkedsemi-vusb/private-regs-have-no-mirror",
                   test_private_regs_have_no_mirror);
    qtest_add_func("/riscv/linkedsemi-vusb/port-block-cpu-only",
                   test_port_block_cpu_only);
    qtest_add_func("/riscv/linkedsemi-vusb/time-count-en-gates-counter",
                   test_time_count_en_gates_counter);
    qtest_add_func("/riscv/linkedsemi-vusb/irq-gated-by-enable",
                   test_irq_gated_by_enable);
    qtest_add_func("/riscv/linkedsemi-vusb/instances-independent",
                   test_instances_independent);

    return g_test_run();
}

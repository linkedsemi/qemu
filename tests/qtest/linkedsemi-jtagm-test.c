/*
 * QTests for the Linkedsemi CMU910PIX JTAG Master controller and its TAP peer.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * for more details.
 */

#include "qemu/osdep.h"
#include "qemu/bitops.h"
#include "libqtest.h"

/* Addresses and IRQs mirror hw/riscv/linkedsemi_c.c. */
#define JTAGM0_BASE          0x000000000130C000ULL
#define JTAGM1_BASE          0x0000000042104000ULL
#define PLIC_PENDING_BASE    0x0000004000001000ULL
#define JTAGM0_IRQ           132
#define JTAGM1_IRQ           131

/* Register offsets, UM V0.6 section 3.23.2. */
#define R_INTR_MSK           0x00
#define R_INTR_CLR           0x04
#define R_INTR_STT           0x08
#define R_INTR_RAW           0x0c
#define R_TMS                0x10
#define R_TDI                0x14
#define R_DW                 0x18
#define R_TDO                0x1c
#define R_FIFO_PUSH          0x20
#define R_CTRL               0x24
#define R_TRST               0x28
#define R_FIFO_WREN          0x2c
#define R_TDO_FT             0x30

#define INTR_TX_FULL         (1u << 0)
#define INTR_TX_EMPTY        (1u << 1)
#define INTR_RX_FULL         (1u << 2)
#define INTR_RX_EMPTY        (1u << 3)
#define INTR_RX_ALMOST_FULL  (1u << 4)
#define INTR_ALL             0x1f

#define FIFO_PUSH_ALL        0x7

#define CTRL_RESET           0x01010008
#define CTRL_WMASK           0x1f1f0fff

#define JTAG_TAP_DEFAULT_IDCODE 0x4c534d01

/* Zephyr jtag_ls driver's TDO FIFO threshold setting. */
#define ZEPHYR_TDO_FT        0

static uint32_t jt_readl(QTestState *qts, uint64_t base, uint32_t off)
{
    return qtest_readl(qts, base + off);
}

static void jt_writel(QTestState *qts, uint64_t base, uint32_t off,
                      uint32_t value)
{
    qtest_writel(qts, base + off, value);
}

static bool plic_pending(QTestState *qts, int irq)
{
    uint32_t word = qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32));

    return word & (1u << (irq % 32));
}

static QTestState *jtagm_qtest_init(const char *extra)
{
    g_autofree char *args =
        g_strdup_printf("-M linkedsemi_c -m 256M -display none -serial none "
                        "-nodefaults %s", extra ? extra : "");

    return qtest_init(args);
}

/* Queue one frame with FIFO_WREN already set and start it immediately. */
static uint32_t jt_frame(QTestState *qts, uint64_t base, uint32_t tms,
                         uint32_t tdi, uint32_t dw)
{
    jt_writel(qts, base, R_FIFO_WREN, 1);
    jt_writel(qts, base, R_TMS, tms);
    jt_writel(qts, base, R_TDI, tdi);
    jt_writel(qts, base, R_DW, dw);
    jt_writel(qts, base, R_FIFO_PUSH, FIFO_PUSH_ALL);
    jt_writel(qts, base, R_FIFO_WREN, 0);
    return jt_readl(qts, base, R_TDO);
}

static void jt_queue_frame(QTestState *qts, uint64_t base, uint32_t tms,
                           uint32_t tdi, uint32_t dw)
{
    jt_writel(qts, base, R_TMS, tms);
    jt_writel(qts, base, R_TDI, tdi);
    jt_writel(qts, base, R_DW, dw);
    jt_writel(qts, base, R_FIFO_PUSH, FIFO_PUSH_ALL);
}

static uint32_t jt_mask(unsigned bits)
{
    return bits >= 32 ? 0xffffffffu : (1u << bits) - 1;
}

/* Five (nine here, matching the drivers) TMS=1 cycles put any TAP in TLR. */
static void tap_reset_to_idle(QTestState *qts, uint64_t base)
{
    jt_frame(qts, base, 0x1ff, 0, 9);
    /* Tick from Test-Logic-Reset to Run-Test/Idle. */
    jt_frame(qts, base, 0x0, 0, 1);
}

/* From Run-Test/Idle: selDR (1), capDR (0), shiftDR (0). */
static void tap_idle_to_shift_dr(QTestState *qts, uint64_t base)
{
    jt_frame(qts, base, 0x1, 0, 3);
}

/* From Run-Test/Idle: selDR, selIR (1), capIR (0), shiftIR (0). */
static void tap_idle_to_shift_ir(QTestState *qts, uint64_t base)
{
    jt_frame(qts, base, 0x3, 0, 4);
}

/* From Exit1: update (1), run-test/idle (0). */
static void tap_exit1_to_idle(QTestState *qts, uint64_t base)
{
    jt_frame(qts, base, 0x1, 0, 2);
}

static uint32_t tap_ir_scan(QTestState *qts, uint64_t base, uint32_t ir,
                            unsigned bits)
{
    uint32_t tdo;

    tap_idle_to_shift_ir(qts, base);
    tdo = jt_frame(qts, base, 1u << (bits - 1), ir, bits);
    tap_exit1_to_idle(qts, base);
    return tdo & jt_mask(bits);
}

static uint32_t tap_dr_scan(QTestState *qts, uint64_t base, uint32_t tdi,
                            unsigned bits)
{
    uint32_t tdo;

    tap_idle_to_shift_dr(qts, base);
    tdo = jt_frame(qts, base, 1u << (bits - 1), tdi, bits);
    tap_exit1_to_idle(qts, base);
    return tdo & jt_mask(bits);
}

static void test_reset_values(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    const uint64_t bases[] = { JTAGM0_BASE, JTAGM1_BASE };

    for (int i = 0; i < ARRAY_SIZE(bases); i++) {
        uint64_t base = bases[i];

        g_assert_cmphex(jt_readl(qts, base, R_INTR_MSK), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_INTR_CLR), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                        INTR_TX_EMPTY | INTR_RX_EMPTY);
        g_assert_cmphex(jt_readl(qts, base, R_TMS), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_TDI), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_DW), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_FIFO_PUSH), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_CTRL), ==, CTRL_RESET);
        g_assert_cmphex(jt_readl(qts, base, R_TRST), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_FIFO_WREN), ==, 0);
        g_assert_cmphex(jt_readl(qts, base, R_TDO_FT), ==, 8);
    }
    g_assert_false(plic_pending(qts, JTAGM0_IRQ));
    g_assert_false(plic_pending(qts, JTAGM1_IRQ));

    qtest_quit(qts);
}

static void test_register_masks(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;

    jt_writel(qts, base, R_INTR_MSK, 0xffffffff);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_MSK), ==, INTR_ALL);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);
    g_assert_true(plic_pending(qts, JTAGM0_IRQ));

    jt_writel(qts, base, R_INTR_MSK, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==, 0);
    g_assert_false(plic_pending(qts, JTAGM0_IRQ));

    jt_writel(qts, base, R_INTR_CLR, INTR_ALL);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_CLR), ==, 0);
    /* Raw bits are live FIFO status and are not cleared while true. */
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);

    /* Read-only interrupt status registers ignore writes. */
    jt_writel(qts, base, R_INTR_STT, 0xffffffff);
    jt_writel(qts, base, R_INTR_RAW, 0xffffffff);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);

    jt_writel(qts, base, R_TMS, 0xdeadbeef);
    jt_writel(qts, base, R_TDI, 0x12345678);
    g_assert_cmphex(jt_readl(qts, base, R_TMS), ==, 0xdeadbeef);
    g_assert_cmphex(jt_readl(qts, base, R_TDI), ==, 0x12345678);

    jt_writel(qts, base, R_DW, 0xffffffff);
    g_assert_cmphex(jt_readl(qts, base, R_DW), ==, 0x3f);

    jt_writel(qts, base, R_CTRL, 0xffffffff);
    g_assert_cmphex(jt_readl(qts, base, R_CTRL), ==, CTRL_WMASK);

    jt_writel(qts, base, R_TRST, 0xffffffff);
    g_assert_cmphex(jt_readl(qts, base, R_TRST), ==, 1);
    jt_writel(qts, base, R_TRST, 0);
    g_assert_cmphex(jt_readl(qts, base, R_TRST), ==, 0);

    jt_writel(qts, base, R_FIFO_WREN, 0xffffffff);
    g_assert_cmphex(jt_readl(qts, base, R_FIFO_WREN), ==, 1);
    jt_writel(qts, base, R_FIFO_WREN, 0);
    g_assert_cmphex(jt_readl(qts, base, R_FIFO_WREN), ==, 0);

    jt_writel(qts, base, R_TDO_FT, 0xffffffff);
    g_assert_cmphex(jt_readl(qts, base, R_TDO_FT), ==, 0xf);

    qtest_quit(qts);
}

static void test_fifo_push_gate_and_depth(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;

    /* Push strobes are ignored while FIFO_WREN is clear. */
    jt_writel(qts, base, R_FIFO_WREN, 0);
    jt_writel(qts, base, R_TMS, 0);
    jt_writel(qts, base, R_TDI, 0);
    jt_writel(qts, base, R_DW, 1);
    jt_writel(qts, base, R_FIFO_PUSH, FIFO_PUSH_ALL);
    jt_writel(qts, base, R_FIFO_WREN, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);
    g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);

    /* Fill the 16-entry TX FIFOs: tx_full asserts, tx_empty clears. */
    jt_writel(qts, base, R_FIFO_WREN, 1);
    for (int i = 0; i < 16; i++) {
        jt_queue_frame(qts, base, 0, 0, 1);
    }
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_FULL | INTR_RX_EMPTY);

    /* A 17th push is rejected while full. */
    jt_queue_frame(qts, base, 0, 0, 1);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_FULL | INTR_RX_EMPTY);

    /* Start: all 16 frames run and fill the TDO FIFO. */
    jt_writel(qts, base, R_FIFO_WREN, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_FULL | INTR_RX_ALMOST_FULL);

    for (int i = 0; i < 16; i++) {
        g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
    }
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);

    qtest_quit(qts);
}

static void test_fifo_backpressure(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;

    /* Fill the TDO FIFO with 16 one-cycle frames. */
    jt_writel(qts, base, R_FIFO_WREN, 1);
    for (int i = 0; i < 16; i++) {
        jt_queue_frame(qts, base, 0, 0, 1);
    }
    jt_writel(qts, base, R_FIFO_WREN, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_FULL | INTR_RX_ALMOST_FULL);

    /* Queue two more frames; they stay in the TX FIFO while RX is full. */
    jt_writel(qts, base, R_FIFO_WREN, 1);
    jt_queue_frame(qts, base, 0, 0, 1);
    jt_queue_frame(qts, base, 0, 0, 1);
    jt_writel(qts, base, R_FIFO_WREN, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_RX_FULL | INTR_RX_ALMOST_FULL);

    /* Each TDO read frees one slot, letting one pending frame run. */
    g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_RX_FULL | INTR_RX_ALMOST_FULL);
    g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_FULL | INTR_RX_ALMOST_FULL);

    for (int i = 0; i < 16; i++) {
        g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
    }
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);

    qtest_quit(qts);
}

static void test_irq_threshold_and_masking(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;

    /* Zephyr style: threshold 0, one queued frame raises almost_full. */
    jt_writel(qts, base, R_TDO_FT, ZEPHYR_TDO_FT);
    jt_writel(qts, base, R_INTR_MSK, INTR_RX_ALMOST_FULL);
    jt_writel(qts, base, R_FIFO_WREN, 1);
    jt_queue_frame(qts, base, 0, 0, 1);
    jt_writel(qts, base, R_FIFO_WREN, 0);

    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_ALMOST_FULL);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==,
                    INTR_RX_ALMOST_FULL);
    g_assert_true(plic_pending(qts, JTAGM0_IRQ));

    /* Clearing does not lower a still-true raw source. */
    jt_writel(qts, base, R_INTR_CLR, INTR_ALL);
    g_assert_true(plic_pending(qts, JTAGM0_IRQ));

    jt_writel(qts, base, R_INTR_MSK, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==, 0);
    g_assert_false(plic_pending(qts, JTAGM0_IRQ));

    jt_writel(qts, base, R_INTR_MSK, INTR_RX_ALMOST_FULL);
    g_assert_true(plic_pending(qts, JTAGM0_IRQ));

    /* Draining TDO drops the level and deasserts the interrupt. */
    g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==, 0);
    g_assert_false(plic_pending(qts, JTAGM0_IRQ));

    qtest_quit(qts);
}

static void test_irq_linux_batch_threshold(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;

    /* Linux style: n frames with threshold n - 1. */
    jt_writel(qts, base, R_TDO_FT, 3);
    jt_writel(qts, base, R_INTR_MSK, INTR_RX_ALMOST_FULL);
    jt_writel(qts, base, R_FIFO_WREN, 1);
    for (int i = 0; i < 4; i++) {
        jt_queue_frame(qts, base, 0, 0, 1);
    }
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==, INTR_RX_EMPTY);
    g_assert_false(plic_pending(qts, JTAGM0_IRQ));

    jt_writel(qts, base, R_FIFO_WREN, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_ALMOST_FULL);
    g_assert_true(plic_pending(qts, JTAGM0_IRQ));

    /* Reading one entry leaves count == 3, not greater than threshold 3. */
    g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_STT), ==, 0);
    g_assert_false(plic_pending(qts, JTAGM0_IRQ));
    for (int i = 0; i < 3; i++) {
        g_assert_cmphex(jt_readl(qts, base, R_TDO), ==, 0);
    }

    qtest_quit(qts);
}

static void test_tap_idcode_scan(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;

    /* Default TRST state works even though the Zephyr driver never sets it. */
    tap_reset_to_idle(qts, base);
    g_assert_cmphex(tap_dr_scan(qts, base, 0, 32), ==,
                    JTAG_TAP_DEFAULT_IDCODE);

    tap_reset_to_idle(qts, base);
    g_assert_cmphex(tap_ir_scan(qts, base, 0x1, 4), ==, 0x1);
    g_assert_cmphex(tap_dr_scan(qts, base, 0, 32), ==,
                    JTAG_TAP_DEFAULT_IDCODE);

    qtest_quit(qts);

    /* Peer properties can be overridden from the command line. */
    qts = jtagm_qtest_init("-global jtag-tap.idcode=0x89abcdef");
    tap_reset_to_idle(qts, JTAGM0_BASE);
    g_assert_cmphex(tap_dr_scan(qts, JTAGM0_BASE, 0, 32), ==, 0x89abcdef);
    qtest_quit(qts);

    qts = jtagm_qtest_init("-global jtag-tap.user-value=0xa5a5f00d");
    tap_reset_to_idle(qts, JTAGM1_BASE);
    g_assert_cmphex(tap_ir_scan(qts, JTAGM1_BASE, 0x2, 4), ==, 0x1);
    g_assert_cmphex(tap_dr_scan(qts, JTAGM1_BASE, 0, 32), ==, 0xa5a5f00d);
    qtest_quit(qts);
}

static void test_tap_ir_bypass_and_user_dr(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;
    uint32_t tdo;

    tap_reset_to_idle(qts, base);

    /* IR capture pattern is 0x1; load BYPASS (all ones). */
    g_assert_cmphex(tap_ir_scan(qts, base, 0xf, 4), ==, 0x1);

    /* BYPASS is a 1-bit register: capture 0, then TDI delayed by one bit. */
    tdo = tap_dr_scan(qts, base, 0xf, 4);
    g_assert_cmphex(tdo, ==, 0xe);

    /* An unknown instruction also selects BYPASS. */
    g_assert_cmphex(tap_ir_scan(qts, base, 0x5, 4), ==, 0x1);
    g_assert_cmphex(tap_dr_scan(qts, base, 0x3, 4), ==, 0x6);

    /* User data register: select with IR 0x2 and write via Update-DR. */
    g_assert_cmphex(tap_ir_scan(qts, base, 0x2, 4), ==, 0x1);
    g_assert_cmphex(tap_dr_scan(qts, base, 0xcafebabe, 32), ==, 0);
    g_assert_cmphex(tap_dr_scan(qts, base, 0, 32), ==, 0xcafebabe);
    /*
     * Update-DR always latches the shift register, so the read scan above
     * wrote back the zero TDI stream.
     */
    g_assert_cmphex(tap_dr_scan(qts, base, 0x13579bdf, 32), ==, 0);
    g_assert_cmphex(tap_dr_scan(qts, base, 0, 32), ==, 0x13579bdf);

    /* A TMS reset selects IDCODE again. */
    tap_reset_to_idle(qts, base);
    g_assert_cmphex(tap_dr_scan(qts, base, 0, 32), ==,
                    JTAG_TAP_DEFAULT_IDCODE);

    /* User register survives TMS reset; TRST resets IR to IDCODE too. */
    g_assert_cmphex(tap_ir_scan(qts, base, 0x2, 4), ==, 0x1);
    jt_writel(qts, base, R_TRST, 0);
    jt_writel(qts, base, R_TRST, 1);
    /* TRST leaves the TAP in Test-Logic-Reset; tick to Idle. */
    jt_frame(qts, base, 0x0, 0, 1);
    g_assert_cmphex(tap_dr_scan(qts, base, 0, 32), ==,
                    JTAG_TAP_DEFAULT_IDCODE);

    qtest_quit(qts);
}

static void test_multiframe_batch(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;
    uint32_t lo, hi, idcode = JTAG_TAP_DEFAULT_IDCODE;

    tap_reset_to_idle(qts, base);
    tap_idle_to_shift_dr(qts, base);

    jt_writel(qts, base, R_TDO_FT, 1);
    jt_writel(qts, base, R_FIFO_WREN, 1);
    jt_queue_frame(qts, base, 0, 0, 16);
    jt_queue_frame(qts, base, BIT(15), 0, 16);
    jt_writel(qts, base, R_FIFO_WREN, 0);

    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_ALMOST_FULL);
    lo = jt_readl(qts, base, R_TDO);
    hi = jt_readl(qts, base, R_TDO);
    g_assert_cmphex(lo, ==, idcode & 0xffff);
    g_assert_cmphex(hi, ==, idcode >> 16);

    tap_exit1_to_idle(qts, base);
    g_assert_cmphex(jt_readl(qts, base, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);

    qtest_quit(qts);
}

static void test_zephyr_byte_frames(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);
    uint64_t base = JTAGM0_BASE;
    uint32_t idcode = JTAG_TAP_DEFAULT_IDCODE;
    uint32_t bytes[4];

    tap_reset_to_idle(qts, base);
    tap_idle_to_shift_dr(qts, base);

    jt_writel(qts, base, R_TDO_FT, ZEPHYR_TDO_FT);
    jt_writel(qts, base, R_FIFO_WREN, 1);
    for (int i = 0; i < 4; i++) {
        uint32_t tms = (i == 3) ? BIT(7) : 0;

        jt_queue_frame(qts, base, tms, 0, 8);
    }
    jt_writel(qts, base, R_FIFO_WREN, 0);

    for (int i = 0; i < 4; i++) {
        bytes[i] = jt_readl(qts, base, R_TDO) & 0xff;
        g_assert_cmphex(bytes[i], ==, (idcode >> (8 * i)) & 0xff);
    }

    tap_exit1_to_idle(qts, base);

    qtest_quit(qts);
}

static void test_two_instances_and_irq_lines(void)
{
    QTestState *qts = jtagm_qtest_init(NULL);

    jt_writel(qts, JTAGM0_BASE, R_TDO_FT, ZEPHYR_TDO_FT);
    jt_writel(qts, JTAGM0_BASE, R_INTR_MSK, INTR_RX_ALMOST_FULL);
    jt_writel(qts, JTAGM1_BASE, R_TDO_FT, ZEPHYR_TDO_FT);
    jt_writel(qts, JTAGM1_BASE, R_INTR_MSK, INTR_RX_ALMOST_FULL);

    jt_writel(qts, JTAGM0_BASE, R_FIFO_WREN, 1);
    jt_queue_frame(qts, JTAGM0_BASE, 0, 0, 1);
    jt_writel(qts, JTAGM0_BASE, R_FIFO_WREN, 0);

    g_assert_true(plic_pending(qts, JTAGM0_IRQ));
    g_assert_false(plic_pending(qts, JTAGM1_IRQ));
    g_assert_cmphex(jt_readl(qts, JTAGM1_BASE, R_INTR_RAW), ==,
                    INTR_TX_EMPTY | INTR_RX_EMPTY);

    jt_writel(qts, JTAGM1_BASE, R_FIFO_WREN, 1);
    jt_queue_frame(qts, JTAGM1_BASE, 0, 0, 1);
    jt_writel(qts, JTAGM1_BASE, R_FIFO_WREN, 0);

    g_assert_true(plic_pending(qts, JTAGM0_IRQ));
    g_assert_true(plic_pending(qts, JTAGM1_IRQ));

    g_assert_cmphex(jt_readl(qts, JTAGM0_BASE, R_TDO), ==, 0);
    g_assert_false(plic_pending(qts, JTAGM0_IRQ));
    g_assert_true(plic_pending(qts, JTAGM1_IRQ));

    g_assert_cmphex(jt_readl(qts, JTAGM1_BASE, R_TDO), ==, 0);
    g_assert_false(plic_pending(qts, JTAGM1_IRQ));

    /* Each master owns a private TAP peer. */
    tap_reset_to_idle(qts, JTAGM0_BASE);
    g_assert_cmphex(tap_ir_scan(qts, JTAGM0_BASE, 0x2, 4), ==, 0x1);
    tap_reset_to_idle(qts, JTAGM1_BASE);
    g_assert_cmphex(tap_dr_scan(qts, JTAGM1_BASE, 0, 32), ==,
                    JTAG_TAP_DEFAULT_IDCODE);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("linkedsemi-jtagm/reset-values", test_reset_values);
    qtest_add_func("linkedsemi-jtagm/register-masks",
                   test_register_masks);
    qtest_add_func("linkedsemi-jtagm/fifo-push-gate-and-depth",
                   test_fifo_push_gate_and_depth);
    qtest_add_func("linkedsemi-jtagm/fifo-backpressure",
                   test_fifo_backpressure);
    qtest_add_func("linkedsemi-jtagm/irq-threshold-and-masking",
                   test_irq_threshold_and_masking);
    qtest_add_func("linkedsemi-jtagm/irq-linux-batch-threshold",
                   test_irq_linux_batch_threshold);
    qtest_add_func("linkedsemi-jtagm/tap-idcode-scan",
                   test_tap_idcode_scan);
    qtest_add_func("linkedsemi-jtagm/tap-ir-bypass-and-user-dr",
                   test_tap_ir_bypass_and_user_dr);
    qtest_add_func("linkedsemi-jtagm/multiframe-batch",
                   test_multiframe_batch);
    qtest_add_func("linkedsemi-jtagm/zephyr-byte-frames",
                   test_zephyr_byte_frames);
    qtest_add_func("linkedsemi-jtagm/two-instances-and-irq-lines",
                   test_two_instances_and_irq_lines);

    return g_test_run();
}

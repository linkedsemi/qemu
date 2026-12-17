/*
 * QTests for the Linkedsemi_c CALC_OTBN (UM V0.6 3.52, p.4947-4951).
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

/* The block lives on the linkedsemi_c machine (hw/riscv/linkedsemi_c.c). */
#define OTBN_BASE           0x0000000001100000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define OTBN_IRQ            138

/* Control registers */
#define R_INTR_STATE        0x000
#define R_INTR_ENABLE       0x004
#define R_INTR_TEST         0x008
#define R_ALERT_TEST        0x00c
#define R_CMD               0x010
#define R_CTRL              0x014
#define R_STATUS            0x018
#define R_ERR_BITS          0x01c
#define R_FATAL_CAUSE       0x020
#define R_INSN_CNT          0x024
#define R_LOAD_CHECKSUM     0x028

/* Memory windows: 8 KiB of IMEM and 3 KiB of DMEM */
#define IMEM_OFF            0x4000
#define IMEM_SIZE           0x2000
#define DMEM_OFF            0x8000
#define DMEM_SIZE           0x0c00

/* CMD values (OpenTitan otbn.hjson; the manual only says "command") */
#define CMD_EXECUTE         0xd8
#define CMD_SEC_WIPE_DMEM   0xc3
#define CMD_SEC_WIPE_IMEM   0x1e

/* STATUS values */
#define ST_IDLE             0x00
#define ST_BUSY_EXECUTE     0x01
#define ST_BUSY_WIPE_DMEM   0x02
#define ST_BUSY_WIPE_IMEM   0x03
#define ST_BUSY_WIPE_INT    0x04
#define ST_LOCKED           0xff

/* ERR_BITS / FATAL_ALERT_CAUSE */
#define ERR_ILLEGAL_BUS_ACCESS  BIT(21)
#define CAUSE_ILLEGAL_BUS_ACCESS BIT(5)

/* The model completes one command after LINKEDSEMI_OTBN_CMD_DELAY_NS (1 ms) */
#define CMD_STEP_NS         1000000

/* STATUS leaves its 0x04 reset value after reset-wipe-us (1 ms by default) */
#define RESET_WIPE_NS       1000000

static QTestState *otbn_qtest_init_raw(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

/* The post-reset internal wipe has to finish before commands are accepted */
static QTestState *otbn_qtest_init(void)
{
    QTestState *qts = otbn_qtest_init_raw();

    qtest_clock_step(qts, RESET_WIPE_NS);
    return qts;
}

static uint32_t otbn_rd(QTestState *qts, uint32_t off)
{
    return qtest_readl(qts, OTBN_BASE + off);
}

static void otbn_wr(QTestState *qts, uint32_t off, uint32_t val)
{
    qtest_writel(qts, OTBN_BASE + off, val);
}

/* Run one command to completion */
static uint32_t otbn_run(QTestState *qts, uint32_t cmd)
{
    otbn_wr(qts, R_CMD, cmd);
    qtest_clock_step(qts, CMD_STEP_NS);
    return otbn_rd(qts, R_STATUS);
}

static bool otbn_pending(QTestState *qts)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (OTBN_IRQ / 32)) &
           BIT(OTBN_IRQ % 32);
}

/* Trigger the fatal ILLEGAL_BUS_ACCESS by touching a window while busy */
static void otbn_fault(QTestState *qts)
{
    otbn_wr(qts, R_CMD, CMD_EXECUTE);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_BUSY_EXECUTE);
    (void)otbn_rd(qts, IMEM_OFF);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_LOCKED);
}

static void test_reset_values(void)
{
    QTestState *qts = otbn_qtest_init_raw();

    /* UM §3.52.2.7, p.4949: STATUS resets to BUSY_SEC_WIPE_INT (0x04) */
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_BUSY_WIPE_INT);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_INTR_ENABLE), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_CTRL), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_ERR_BITS), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_FATAL_CAUSE), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_INSN_CNT), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_LOAD_CHECKSUM), ==, 0);
    /* write-only registers read as zero */
    g_assert_cmphex(otbn_rd(qts, R_CMD), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_INTR_TEST), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_ALERT_TEST), ==, 0);
    g_assert_false(otbn_pending(qts));

    /*
     * The internal wipe is not a command: it finishes silently and unlocks
     * the IMEM/DMEM windows.
     */
    qtest_clock_step(qts, RESET_WIPE_NS);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_IDLE);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE), ==, 0);
    g_assert_false(otbn_pending(qts));
    g_assert_cmphex(otbn_rd(qts, IMEM_OFF), ==, 0);
    g_assert_cmphex(otbn_rd(qts, DMEM_OFF), ==, 0);

    qtest_quit(qts);
}

static void test_execute_completes(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_wr(qts, R_CMD, CMD_EXECUTE);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_BUSY_EXECUTE);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE), ==, 0);

    qtest_clock_step(qts, CMD_STEP_NS);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_IDLE);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE) & BIT(0), ==, BIT(0));
    g_assert_cmphex(otbn_rd(qts, R_ERR_BITS), ==, 0);

    qtest_quit(qts);
}

/* A window access while busy is dropped and raises a fatal error */
static void test_busy_window_access_faults(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_fault(qts);
    g_assert_cmphex(otbn_rd(qts, R_ERR_BITS) & ERR_ILLEGAL_BUS_ACCESS,
                    ==, ERR_ILLEGAL_BUS_ACCESS);
    g_assert_cmphex(otbn_rd(qts, R_FATAL_CAUSE),
                    ==, CAUSE_ILLEGAL_BUS_ACCESS);

    /* the command that was in flight must never complete */
    qtest_clock_step(qts, CMD_STEP_NS);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_LOCKED);

    qtest_quit(qts);
}

static void test_wipe_dmem(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_wr(qts, DMEM_OFF, 0xdeadbeef);
    otbn_wr(qts, R_CMD, CMD_SEC_WIPE_DMEM);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_BUSY_WIPE_DMEM);

    qtest_clock_step(qts, CMD_STEP_NS);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_IDLE);
    g_assert_cmphex(otbn_rd(qts, DMEM_OFF), ==, 0);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE) & BIT(0), ==, BIT(0));

    qtest_quit(qts);
}

static void test_wipe_imem(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_wr(qts, IMEM_OFF, 0xcafebabe);
    g_assert_cmphex(otbn_run(qts, CMD_SEC_WIPE_IMEM), ==, ST_IDLE);
    g_assert_cmphex(otbn_rd(qts, IMEM_OFF), ==, 0);
    /* DMEM is untouched by the IMEM wipe */
    otbn_wr(qts, DMEM_OFF, 0x1);
    g_assert_cmphex(otbn_rd(qts, DMEM_OFF), ==, 0x1);

    qtest_quit(qts);
}

/* ERR_BITS and INSN_CNT clear on any write, not only on a write of one */
static void test_clear_on_any_write(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_fault(qts);
    g_assert_cmpuint(otbn_rd(qts, R_ERR_BITS), !=, 0);
    otbn_wr(qts, R_ERR_BITS, 0xffffffff);
    g_assert_cmphex(otbn_rd(qts, R_ERR_BITS), ==, 0);
    /* FATAL_ALERT_CAUSE is read-only and keeps the cause */
    g_assert_cmphex(otbn_rd(qts, R_FATAL_CAUSE),
                    ==, CAUSE_ILLEGAL_BUS_ACCESS);

    otbn_wr(qts, R_INSN_CNT, 0x1234);
    g_assert_cmphex(otbn_rd(qts, R_INSN_CNT), ==, 0);

    /* LOAD_CHECKSUM is plain read/write */
    otbn_wr(qts, R_LOAD_CHECKSUM, 0xdeadbeef);
    g_assert_cmphex(otbn_rd(qts, R_LOAD_CHECKSUM), ==, 0xdeadbeef);

    qtest_quit(qts);
}

static void test_intr_test(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_wr(qts, R_INTR_TEST, BIT(0));
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE) & BIT(0), ==, BIT(0));
    /* INTR_STATE is write-one-to-clear */
    otbn_wr(qts, R_INTR_STATE, BIT(0));
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE), ==, 0);

    qtest_quit(qts);
}

/* The done interrupt reaches PLIC source 138 */
static void test_irq_to_plic(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_wr(qts, R_INTR_ENABLE, BIT(0));
    g_assert_cmphex(otbn_run(qts, CMD_EXECUTE), ==, ST_IDLE);
    g_assert_true(otbn_pending(qts));

    otbn_wr(qts, R_INTR_STATE, BIT(0));
    g_assert_false(otbn_pending(qts));

    qtest_quit(qts);
}

static void test_irq_gated_by_ie(void)
{
    QTestState *qts = otbn_qtest_init();

    g_assert_cmphex(otbn_run(qts, CMD_EXECUTE), ==, ST_IDLE);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE) & BIT(0), ==, BIT(0));
    g_assert_false(otbn_pending(qts));

    qtest_quit(qts);
}

/* CTRL writes are ignored while the core is not idle */
static void test_ctrl_ignored_when_busy(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_wr(qts, R_CMD, CMD_EXECUTE);
    otbn_wr(qts, R_CTRL, 1);
    g_assert_cmphex(otbn_rd(qts, R_CTRL), ==, 0);

    qtest_clock_step(qts, CMD_STEP_NS);
    otbn_wr(qts, R_CTRL, 1);
    g_assert_cmphex(otbn_rd(qts, R_CTRL), ==, 1);

    qtest_quit(qts);
}

/* Unrecognized commands are ignored (otbn.hjson) */
static void test_unknown_cmd_ignored(void)
{
    QTestState *qts = otbn_qtest_init();

    otbn_wr(qts, R_CMD, 0x55);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_IDLE);
    qtest_clock_step(qts, CMD_STEP_NS);
    g_assert_cmphex(otbn_rd(qts, R_STATUS), ==, ST_IDLE);
    g_assert_cmphex(otbn_rd(qts, R_INTR_STATE), ==, 0);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-otbn/reset-values", test_reset_values);
    qtest_add_func("/riscv/linkedsemi-otbn/execute-completes",
                   test_execute_completes);
    qtest_add_func("/riscv/linkedsemi-otbn/busy-window-access-faults",
                   test_busy_window_access_faults);
    qtest_add_func("/riscv/linkedsemi-otbn/wipe-dmem", test_wipe_dmem);
    qtest_add_func("/riscv/linkedsemi-otbn/wipe-imem", test_wipe_imem);
    qtest_add_func("/riscv/linkedsemi-otbn/clear-on-any-write",
                   test_clear_on_any_write);
    qtest_add_func("/riscv/linkedsemi-otbn/intr-test", test_intr_test);
    qtest_add_func("/riscv/linkedsemi-otbn/irq-to-plic", test_irq_to_plic);
    qtest_add_func("/riscv/linkedsemi-otbn/irq-gated-by-ie",
                   test_irq_gated_by_ie);
    qtest_add_func("/riscv/linkedsemi-otbn/ctrl-ignored-when-busy",
                   test_ctrl_ignored_when_busy);
    qtest_add_func("/riscv/linkedsemi-otbn/unknown-cmd-ignored",
                   test_unknown_cmd_ignored);

    return g_test_run();
}

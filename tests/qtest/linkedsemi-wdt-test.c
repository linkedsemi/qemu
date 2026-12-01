/*
 * QTests for the Linkedsemi WDT (CMU910PIX).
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
#include "qemu/timer.h"
#include "libqtest.h"

/*
 * The watchdogs live on the linkedsemi_c machine; addresses mirror
 * hw/riscv/linkedsemi_c.c and the UM (C908 interrupt numbers).
 */
#define WDT0_BASE           0x0000000001301000ULL
#define WDT7_BASE           0x0000006050F000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define WDT0_IRQ            2
#define WDT7_IRQ            111

/* Register offsets (CMU910PIX UM §3.29.2.1-2.4, p.3920-3921) */
#define R_LOAD              0x000
#define R_CTRL              0x004
#define R_CNT               0x008
#define R_INTR              0x00c

/* wdt_ctrl bits */
#define WDT_EN             BIT(0)
#define WDT_RST_EN         BIT(1)
#define WDT_INTR_CLR       BIT(2)   /* level: reset value is 1 */
#define WDT_CNT_CLR        BIT(3)   /* W1T: reloads wdt_load */

/* Model default: clk_cpll_32k, see LINKEDSEMI_WDT_CLK_HZ */
#define WDT_CLK_HZ          32768

static QTestState *wdt_qtest_init(void)
{
    /*
     * The model runs its counter off QEMU_CLOCK_VIRTUAL, so qtest_clock_step()
     * drives it deterministically.  Watchdog resets are disabled here; the one
     * test that needs them passes -watchdog-action reset explicitly.
     */
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none "
                      "-watchdog-action none");
}

/* Same machine, but the second underflow really resets the system. */
static QTestState *wdt_reset_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none "
                      "-watchdog-action reset");
}

static uint32_t wdt_read(QTestState *qts, uint64_t base, unsigned int offset)
{
    return qtest_readl(qts, base + offset);
}

static void wdt_write(QTestState *qts, uint64_t base, unsigned int offset,
                      uint32_t value)
{
    qtest_writel(qts, base + offset, value);
}

static uint32_t plic_pending(QTestState *qts, int irq)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32));
}

/* One counter tick at the default LRC rate. */
static int64_t ticks_to_ns(uint32_t ticks)
{
    return (int64_t)ticks * NANOSECONDS_PER_SECOND / WDT_CLK_HZ;
}

/* Reset state of one instance (UM: load 0, ctrl 0x4, cnt 0xffffffff). */
static void check_reset_values(QTestState *qts, uint64_t base)
{
    g_assert_cmphex(wdt_read(qts, base, R_LOAD), ==, 0);
    g_assert_cmphex(wdt_read(qts, base, R_CTRL), ==, WDT_INTR_CLR);
    g_assert_cmphex(wdt_read(qts, base, R_CNT), ==, 0xffffffff);
    g_assert_cmphex(wdt_read(qts, base, R_INTR), ==, 0);
}

/* Both modelled instances reset to the documented values. */
static void test_reset_values(void)
{
    QTestState *qts = wdt_qtest_init();

    check_reset_values(qts, WDT0_BASE);
    check_reset_values(qts, WDT7_BASE);

    qtest_quit(qts);
}

/* A 0->1 edge of wdt_en loads wdt_load and the counter starts running. */
static void test_enable_loads_counter(void)
{
    QTestState *qts = wdt_qtest_init();

    wdt_write(qts, WDT0_BASE, R_LOAD, 1000);
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN);

    /* right after enabling the counter is still (almost) at wdt_load */
    g_assert_cmpuint(wdt_read(qts, WDT0_BASE, R_CNT), >, 990);
    g_assert_cmpuint(wdt_read(qts, WDT0_BASE, R_CNT), <=, 1000);

    qtest_clock_step(qts, ticks_to_ns(100));
    g_assert_cmpuint(wdt_read(qts, WDT0_BASE, R_CNT), <, 901);
    g_assert_cmpuint(wdt_read(qts, WDT0_BASE, R_CNT), >, 890);

    qtest_quit(qts);
}

/* First underflow raises wdt_intr[0] and the PLIC line. */
static void test_timeout_irq(void)
{
    QTestState *qts = wdt_qtest_init();
    uint32_t plic_bit = BIT(WDT0_IRQ % 32);

    wdt_write(qts, WDT0_BASE, R_LOAD, 64);
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN);

    /* not due yet */
    qtest_clock_step(qts, ticks_to_ns(32));
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 0);
    g_assert_cmphex(plic_pending(qts, WDT0_IRQ) & plic_bit, ==, 0);

    /* passed the reload value: interrupt is pending */
    qtest_clock_step(qts, ticks_to_ns(200));
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 1);
    g_assert_cmphex(plic_pending(qts, WDT0_IRQ) & plic_bit, ==, plic_bit);

    /* wdt_intr_clr is level based: writing 1 clears status and IRQ */
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN | WDT_INTR_CLR);
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 0);
    g_assert_cmphex(plic_pending(qts, WDT0_IRQ) & plic_bit, ==, 0);

    qtest_quit(qts);
}


/* wdt_cnt_clr (W1T) reloads the counter from wdt_load without stopping it. */
static void test_feed_reloads(void)
{
    QTestState *qts = wdt_qtest_init();

    wdt_write(qts, WDT7_BASE, R_LOAD, 64);
    wdt_write(qts, WDT7_BASE, R_CTRL, WDT_EN);
    qtest_clock_step(qts, ticks_to_ns(32));

    g_assert_cmpuint(wdt_read(qts, WDT7_BASE, R_CNT), <, 40);

    /* feed the dog: cnt_clr is a write-1 pulse and reads back as 0 */
    wdt_write(qts, WDT7_BASE, R_CTRL, WDT_EN | WDT_CNT_CLR);
    g_assert_cmphex(wdt_read(qts, WDT7_BASE, R_CTRL) & WDT_CNT_CLR, ==, 0);
    g_assert_cmpuint(wdt_read(qts, WDT7_BASE, R_CNT), >, 60);

    /* the timeout moved out by the reload, so still no interrupt */
    qtest_clock_step(qts, ticks_to_ns(32));
    g_assert_cmphex(wdt_read(qts, WDT7_BASE, R_INTR), ==, 0);

    qtest_clock_step(qts, ticks_to_ns(200));
    g_assert_cmphex(wdt_read(qts, WDT7_BASE, R_INTR), ==, 1);

    qtest_quit(qts);
}

/* Clearing wdt_en freezes the counter; no interrupt is raised afterwards. */
static void test_stop_freezes(void)
{
    QTestState *qts = wdt_qtest_init();
    uint32_t frozen;

    wdt_write(qts, WDT0_BASE, R_LOAD, 64);
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN);
    qtest_clock_step(qts, ticks_to_ns(16));

    /* clear wdt_en */
    wdt_write(qts, WDT0_BASE, R_CTRL, 0);
    frozen = wdt_read(qts, WDT0_BASE, R_CNT);
    g_assert_cmpuint(frozen, <, 64);

    qtest_clock_step(qts, ticks_to_ns(500));
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_CNT), ==, frozen);
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 0);

    qtest_quit(qts);
}

/*
 * wdt_load is 0 out of reset and the counter reloads from it on every
 * underflow (UM 3.29), so a zero load is the shortest period (1 tick)
 * rather than a special case.  It must neither wedge QEMU nor stall.
 */
static void test_zero_load_min_period(void)
{
    QTestState *qts = wdt_qtest_init();

    /* enable while wdt_load still holds its reset value */
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN);
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_LOAD), ==, 0);

    /* the counter underflows after a single tick */
    qtest_clock_step(qts, ticks_to_ns(200));
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 1);

    qtest_quit(qts);
}

/* Clearing wdt_load while running only matters at the next reload. */
static void test_load_cleared_while_running(void)
{
    QTestState *qts = wdt_qtest_init();

    wdt_write(qts, WDT7_BASE, R_LOAD, 64);
    wdt_write(qts, WDT7_BASE, R_CTRL, WDT_EN);
    qtest_clock_step(qts, ticks_to_ns(16));

    /* the running period is not touched ... */
    wdt_write(qts, WDT7_BASE, R_LOAD, 0);
    g_assert_cmpuint(wdt_read(qts, WDT7_BASE, R_CNT), >, 40);
    g_assert_cmphex(wdt_read(qts, WDT7_BASE, R_INTR), ==, 0);

    /* ... the underflow then reloads the 1 tick minimum, still no hang */
    qtest_clock_step(qts, ticks_to_ns(200));
    g_assert_cmphex(wdt_read(qts, WDT7_BASE, R_INTR), ==, 1);

    /* a later non-zero load is picked up by the next feed */
    wdt_write(qts, WDT7_BASE, R_LOAD, 64);
    wdt_write(qts, WDT7_BASE, R_CTRL, WDT_EN | WDT_CNT_CLR);
    g_assert_cmpuint(wdt_read(qts, WDT7_BASE, R_CNT), >, 60);

    qtest_quit(qts);
}

/*
 * Two underflows without servicing the watchdog reset the system (UM 3.29).
 * Needs a real watchdog action, so this test asks for -watchdog-action reset.
 */
static void test_second_timeout_resets(void)
{
    QTestState *qts = wdt_reset_qtest_init();

    wdt_write(qts, WDT7_BASE, R_LOAD, 64);
    wdt_write(qts, WDT7_BASE, R_CTRL, WDT_EN | WDT_RST_EN);

    /* first underflow: interrupt only (do not step past a second one) */
    qtest_clock_step(qts, ticks_to_ns(100));
    g_assert_cmphex(wdt_read(qts, WDT7_BASE, R_INTR), ==, 1);

    /* second underflow with the interrupt still pending: system reset */
    qtest_clock_step(qts, ticks_to_ns(100));
    /* after the reset every register is back at its reset value */
    check_reset_values(qts, WDT7_BASE);
    check_reset_values(qts, WDT0_BASE);

    qtest_quit(qts);
}

/* Clearing the interrupt after the first underflow cancels the reset. */
static void test_clear_intr_cancels_reset(void)
{
    QTestState *qts = wdt_reset_qtest_init();

    wdt_write(qts, WDT0_BASE, R_LOAD, 64);
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN | WDT_RST_EN);

    /* first underflow at tick 64, the second one would be at tick 128 */
    qtest_clock_step(qts, ticks_to_ns(100));
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 1);

    /* clear the interrupt, then drop the level so it can be raised again */
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN | WDT_RST_EN | WDT_INTR_CLR);
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 0);
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN | WDT_RST_EN);

    /* tick 128 is now a first underflow again: interrupt, but no reset */
    qtest_clock_step(qts, ticks_to_ns(40));
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 1);
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_LOAD), ==, 64);

    qtest_quit(qts);
}

/* Without wdt_rst_en the second underflow neither resets nor stops. */
static void test_no_rst_en_keeps_running(void)
{
    QTestState *qts = wdt_reset_qtest_init();

    wdt_write(qts, WDT0_BASE, R_LOAD, 64);
    wdt_write(qts, WDT0_BASE, R_CTRL, WDT_EN);

    qtest_clock_step(qts, ticks_to_ns(500));
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_LOAD), ==, 64);
    g_assert_cmphex(wdt_read(qts, WDT0_BASE, R_INTR), ==, 1);
    /* still counting down inside a period */
    g_assert_cmpuint(wdt_read(qts, WDT0_BASE, R_CNT), <=, 64);
    g_assert_cmpuint(wdt_read(qts, WDT0_BASE, R_CNT), >, 0);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-wdt/reset-values", test_reset_values);
    qtest_add_func("/riscv/linkedsemi-wdt/enable-loads-counter",
                   test_enable_loads_counter);
    qtest_add_func("/riscv/linkedsemi-wdt/timeout-irq", test_timeout_irq);
    qtest_add_func("/riscv/linkedsemi-wdt/feed-reloads", test_feed_reloads);
    qtest_add_func("/riscv/linkedsemi-wdt/stop-freezes", test_stop_freezes);
    qtest_add_func("/riscv/linkedsemi-wdt/zero-load-min-period",
                   test_zero_load_min_period);
    qtest_add_func("/riscv/linkedsemi-wdt/load-cleared-while-running",
                   test_load_cleared_while_running);
    qtest_add_func("/riscv/linkedsemi-wdt/second-timeout-resets",
                   test_second_timeout_resets);
    qtest_add_func("/riscv/linkedsemi-wdt/clear-intr-cancels-reset",
                   test_clear_intr_cancels_reset);
    qtest_add_func("/riscv/linkedsemi-wdt/no-rst-en-keeps-running",
                   test_no_rst_en_keeps_running);

    return g_test_run();
}


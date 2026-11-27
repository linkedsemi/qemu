/*
 * QTests for the Linkedsemi RTC (CMU910PIX).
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
 * The controller lives on the linkedsemi_c machine; the addresses below mirror
 * hw/riscv/linkedsemi_c.c and include/hw/rtc/linkedsemi_rtc.h.
 */
#define RTC_BASE            0x0000000042126000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define RTC_PLIC_IRQ        116

/* Register offsets (CMU910PIX UM V0.6 §3.30.2.1-2.7, p.3922-3924) */
#define R_CTRL              0x000
#define R_CALIB             0x004
#define R_SET_TGT0          0x008
#define R_SET_TGT1          0x00c
#define R_CUR0              0x010
#define R_CUR1              0x014
#define R_INTR              0x018

/* rtc_ctrl bits */
#define CTRL_EN             BIT(0)
#define CTRL_CALIB_EN       BIT(1)
#define CTRL_ALARM_EN       BIT(2)
#define CTRL_SET_TGGL       BIT(3)
#define CTRL_INTR_CLR       BIT(4)

/*
 * Field layout helpers (keep in sync with the device's REG32/FIELD macros).
 *
 * Field encoding (CMU910PIX UM 3.30): sec/min/hour are 0-based, day is
 * 1..31 (0 is meaningless), month is 1..12, year is the 8-bit offset from
 * 2000 (2026 -> 26).  T0()/T1() take calendar values and encode them;
 * RAW0()/RAW1() take raw field values (used for the reset-value assertions).
 */
#define RAW0(sec, min, hour, day)                                   \
    (((sec)  & 0x3f)       | (((min)  & 0x3f) << 8)  |              \
     (((hour) & 0x1f) << 16) | (((day) & 0x1f) << 24))
#define RAW1(week, mon, year)                                       \
    (((week) & 0x7) | (((mon) & 0xf) << 4) | (((year) & 0xff) << 8))

#define T0(sec, min, hour, day)     RAW0(sec, min, hour, day)
#define T1(week, mon, yy)           RAW1(week, mon, yy)

/* Reserved bits read as zero / are ignored on write. */
#define T0_MASK             0x1f3f3f3f
#define T1_MASK             0x0000fff7

static QTestState *rtc_qtest_init(void)
{
    /*
     * clock=vm makes rtc_clock follow the virtual clock, so the alarm timer
     * can be driven deterministically with qtest_clock_step().  A fixed base
     * keeps the expected calendar values readable.
     */
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none "
                      "-rtc base=2026-01-01T00:00:00,clock=vm");
}

static uint32_t rtc_read(QTestState *qts, unsigned int offset)
{
    return qtest_readl(qts, RTC_BASE + offset);
}

static void rtc_write(QTestState *qts, unsigned int offset, uint32_t value)
{
    qtest_writel(qts, RTC_BASE + offset, value);
}

static uint32_t plic_pending(QTestState *qts)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (RTC_PLIC_IRQ / 32));
}

/*
 * Load the calendar the way the vendor driver does: read-modify-write CTRL so
 * that SET_TGGL is raised and then never explicitly cleared again -- it is a
 * write-1 trigger / self-clearing pulse.  It must also work while rtc_en = 0
 * (that is the sequence the vendor driver uses), see test_load_while_stopped().
 */
static void rtc_load_time(QTestState *qts, uint32_t tgt0, uint32_t tgt1)
{
    uint32_t ctrl = rtc_read(qts, R_CTRL) & ~CTRL_SET_TGGL;

    rtc_write(qts, R_SET_TGT0, tgt0);
    rtc_write(qts, R_SET_TGT1, tgt1);
    rtc_write(qts, R_CTRL, ctrl | CTRL_EN | CTRL_SET_TGGL);
}

/* 0x000 CTRL resets to 0x10 (INTR_CLR is 1), CURx fields reset to 1. */
static void test_reset_values(void)
{
    QTestState *qts = rtc_qtest_init();

    g_assert_cmphex(rtc_read(qts, R_CTRL), ==, CTRL_INTR_CLR);
    g_assert_cmphex(rtc_read(qts, R_CALIB), ==, 0);
    g_assert_cmphex(rtc_read(qts, R_SET_TGT0), ==, 0);
    g_assert_cmphex(rtc_read(qts, R_SET_TGT1), ==, 0);
    /* CURx fields reset to 1; sec/min/hour are 0-based (00:00:01). */
    g_assert_cmphex(rtc_read(qts, R_CUR0), ==, RAW0(1, 1, 1, 1));
    g_assert_cmphex(rtc_read(qts, R_CUR1), ==, RAW1(1, 1, 1));
    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 0);

    qtest_quit(qts);
}

/* CUR0/CUR1/INTR are read-only: writes must be dropped. */
static void test_read_only_regs(void)
{
    QTestState *qts = rtc_qtest_init();

    rtc_write(qts, R_CUR0, 0xdeadbeef);
    rtc_write(qts, R_CUR1, 0xdeadbeef);
    rtc_write(qts, R_INTR, 0xffffffff);

    g_assert_cmphex(rtc_read(qts, R_CUR0), ==, RAW0(1, 1, 1, 1));
    g_assert_cmphex(rtc_read(qts, R_CUR1), ==, RAW1(1, 1, 1));
    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 0);

    qtest_quit(qts);
}

/* SET_TGGL write-1 trigger loads SET_TGT0/1 into the calendar. */
static void test_set_time(void)
{
    QTestState *qts = rtc_qtest_init();

    /* 2026-06-19 12:15:30 */
    rtc_load_time(qts, T0(30, 15, 12, 19), T1(4, 6, 26));

    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(30, 15, 12, 19));
    /* WEEK is derived from the date on the read path, so ignore it here. */
    g_assert_cmphex(rtc_read(qts, R_CUR1) & 0xfff0, ==,
                    T1(0, 6, 26) & 0xfff0);
    /* UM 3.30: year is an offset from 2000, so 2026 -> 26 (0x1a) */
    g_assert_cmphex(T1(4, 6, 26), ==, 0x00001a64);

    qtest_quit(qts);
}

/* While rtc_en is set, the calendar advances with the (virtual) clock. */
static void test_time_advances(void)
{
    QTestState *qts = rtc_qtest_init();

    rtc_load_time(qts, T0(30, 15, 12, 19), T1(4, 6, 26));

    /* qtest_clock_step() takes nanoseconds */
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(31, 15, 12, 19));

    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(32, 15, 12, 19));

    qtest_quit(qts);
}

/*
 * Alarm: counter matching SET_TGT (SEC..YEAR) raises INTR[0] and drives the
 * PLIC line; INTR_CLR drops both.
 */
static void test_alarm_irq(void)
{
    QTestState *qts = rtc_qtest_init();
    uint32_t plic_bit = BIT(RTC_PLIC_IRQ % 32);

    rtc_load_time(qts, T0(0, 0, 0, 1), T1(4, 1, 26));

    /* Alarm 2 s after the loaded time */
    rtc_write(qts, R_SET_TGT0, T0(2, 0, 0, 1));
    rtc_write(qts, R_SET_TGT1, T1(4, 1, 26));
    rtc_write(qts, R_CTRL, CTRL_EN | CTRL_ALARM_EN);

    /* +1 s: not due yet */
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 0);

    /* +1.5 s (2.5 s total): the 2 s target has been passed */
    qtest_clock_step(qts, 3 * NANOSECONDS_PER_SECOND / 2);
    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 1);
    g_assert_cmphex(plic_pending(qts) & plic_bit, ==, plic_bit);

    /* Writing 1 to INTR_CLR clears the status and lowers the IRQ */
    rtc_write(qts, R_CTRL, CTRL_EN | CTRL_ALARM_EN | CTRL_INTR_CLR);
    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 0);
    g_assert_cmphex(plic_pending(qts) & plic_bit, ==, 0);

    qtest_quit(qts);
}

/* The alarm must not fire while the RTC counter is stopped (rtc_en = 0). */
static void test_alarm_gated_by_enable(void)
{
    QTestState *qts = rtc_qtest_init();

    rtc_load_time(qts, T0(0, 0, 0, 1), T1(4, 1, 26));
    rtc_write(qts, R_SET_TGT0, T0(2, 0, 0, 1));
    rtc_write(qts, R_SET_TGT1, T1(4, 1, 26));
    rtc_write(qts, R_CTRL, CTRL_EN | CTRL_ALARM_EN);

    /* Stop the RTC (keep the alarm enabled), then let time pass */
    rtc_write(qts, R_CTRL, CTRL_ALARM_EN);
    qtest_clock_step(qts, 3 * NANOSECONDS_PER_SECOND);

    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 0);

    qtest_quit(qts);
}

/*
 * Two consecutive loads (the vendor driver read-modify-write sequence)
 * must both take effect, and:
 *   1) set_tggl is a write-1 trigger that reads back as 0, so modelling
 *      it as a level edge would break every load after the first;
 *   2) the second load replaces the base instead of accumulating.
 */
static void test_set_time_twice(void)
{
    QTestState *qts = rtc_qtest_init();

    /* First load: 2026-06-19 12:15:30; the trigger reads back as 0. */
    rtc_load_time(qts, T0(30, 15, 12, 19), T1(4, 6, 26));
    g_assert_cmphex(rtc_read(qts, R_CTRL) & CTRL_SET_TGGL, ==, 0);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(30, 15, 12, 19));
    /* WEEK is derived from the date; only compare MON/YEAR. */
    g_assert_cmphex(rtc_read(qts, R_CUR1) & 0xfff0, ==,
                    T1(0, 6, 26) & 0xfff0);

    /* Second load: re-asserting the trigger must load and replace. */
    rtc_load_time(qts, T0(10, 20, 8, 5), T1(2, 3, 27));
    g_assert_cmphex(rtc_read(qts, R_CTRL) & CTRL_SET_TGGL, ==, 0);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==, T0(10, 20, 8, 5));
    g_assert_cmphex(rtc_read(qts, R_CUR1) & 0xfff0, ==,
                    T1(0, 3, 27) & 0xfff0);

    /* Replacement means no drift: +1 s advances exactly one second. */
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==, T0(11, 20, 8, 5));

    qtest_quit(qts);
}

/*
 * The alarm target is a *guest* time: it must be compared against the guest
 * clock (rtc_clock + offset), not against the raw rtc_clock.
 * Guest time is moved to year 2027 while the host base stays at 2026; the
 * alarm 2 s later must fire after 2 s of virtual time, not "immediately".
 */
static void test_alarm_after_time_jump(void)
{
    QTestState *qts = rtc_qtest_init();

    rtc_load_time(qts, T0(0, 0, 0, 1), T1(4, 1, 27));

    rtc_write(qts, R_SET_TGT0, T0(2, 0, 0, 1));
    rtc_write(qts, R_SET_TGT1, T1(4, 1, 27));
    rtc_write(qts, R_CTRL, CTRL_EN | CTRL_ALARM_EN);

    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 0);
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 0);
    qtest_clock_step(qts, 3 * NANOSECONDS_PER_SECOND / 2);
    g_assert_cmphex(rtc_read(qts, R_INTR), ==, 1);

    qtest_quit(qts);
}

/* Vendor sequence: rtc_en 1->0, write TGT, set_tggl, rtc_en 0->1. */
static void test_load_while_stopped(void)
{
    QTestState *qts = rtc_qtest_init();

    rtc_write(qts, R_CTRL, CTRL_EN);
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);

    rtc_write(qts, R_CTRL, 0);                              /* 停表 */
    rtc_write(qts, R_SET_TGT0, T0(30, 15, 12, 19));
    rtc_write(qts, R_SET_TGT1, T1(4, 6, 26));
    rtc_write(qts, R_CTRL, CTRL_SET_TGGL);                  /* en=0 时装载 */
    rtc_write(qts, R_CTRL, CTRL_EN);                        /* 重新开表 */

    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==, T0(30, 15, 12, 19));
    g_assert_cmphex(rtc_read(qts, R_CUR1) & 0xfff0, ==,
                    T1(0, 6, 26) & 0xfff0);

    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==, T0(31, 15, 12, 19));

    qtest_quit(qts);
}

/*
 * UM 3.30: day 0 is meaningless and month is 1-12, so loading such a
 * SET_TGT0/1 is WARL: day becomes 1 and month becomes January.
 */
static void test_warl_invalid_fields(void)
{
    QTestState *qts = rtc_qtest_init();

    /* day = 0, month = 0 */
    rtc_write(qts, R_SET_TGT0, RAW0(10, 20, 8, 0));
    rtc_write(qts, R_SET_TGT1, RAW1(0, 0, 26));

    rtc_write(qts, R_CTRL, CTRL_EN | CTRL_SET_TGGL);

    /* day is loaded as 1 */
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==, T0(10, 20, 8, 1));
    /* month is loaded as January, year is kept (2026 -> 26) */
    g_assert_cmphex(rtc_read(qts, R_CUR1) & 0x00f0, ==, 0x0010);
    g_assert_cmphex(rtc_read(qts, R_CUR1) & 0xff00, ==,
                    RAW1(0, 0, 26) & 0xff00);

    qtest_quit(qts);
}

/* Stopping the RTC freezes the calendar; re-enabling resumes from there. */
static void test_stop_and_resume(void)
{
    QTestState *qts = rtc_qtest_init();

    rtc_load_time(qts, T0(30, 15, 12, 19), T1(4, 6, 26));
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(31, 15, 12, 19));

    rtc_write(qts, R_CTRL, 0);                  /* stop */
    qtest_clock_step(qts, 10 * NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(31, 15, 12, 19));

    rtc_write(qts, R_CTRL, CTRL_EN);            /* resume */
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(31, 15, 12, 19));
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    g_assert_cmphex(rtc_read(qts, R_CUR0) & T0_MASK, ==,
                    T0(32, 15, 12, 19));

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-rtc/reset-values", test_reset_values);
    qtest_add_func("/riscv/linkedsemi-rtc/read-only-regs", test_read_only_regs);
    qtest_add_func("/riscv/linkedsemi-rtc/set-time", test_set_time);
    qtest_add_func("/riscv/linkedsemi-rtc/time-advances", test_time_advances);
    qtest_add_func("/riscv/linkedsemi-rtc/alarm-irq", test_alarm_irq);
    qtest_add_func("/riscv/linkedsemi-rtc/alarm-gated-by-enable",
                   test_alarm_gated_by_enable);
    qtest_add_func("/riscv/linkedsemi-rtc/set-time-twice", test_set_time_twice);
    qtest_add_func("/riscv/linkedsemi-rtc/load-while-stopped",
                   test_load_while_stopped);
    qtest_add_func("/riscv/linkedsemi-rtc/alarm-after-time-jump",
                   test_alarm_after_time_jump);
    qtest_add_func("/riscv/linkedsemi-rtc/warl-invalid-fields",
                   test_warl_invalid_fields);
    qtest_add_func("/riscv/linkedsemi-rtc/stop-and-resume",
                   test_stop_and_resume);

    return g_test_run();
}

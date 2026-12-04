/*
 * QTests for the Linkedsemi FAN_PWM controller (CMU910PIX).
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
 * The block lives on the linkedsemi_c machine; the address and the interrupt
 * number mirror hw/riscv/linkedsemi_c.c and the UM (C908 interrupt column).
 */
#define PWM_BASE            0x0000000042120000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define PWM_IRQ             129

/* Register offsets (CMU910 UM §3.32.2, p.3987-4008) */
#define R_EN                0x000
#define R_PRE_DIV           0x004
#define R_INTR_MSK          0x010
#define R_INTR_CLR          0x014
#define R_INTR_STT          0x018
#define R_INTR_RAW          0x01c
#define R_CTRL(ch)          (0x020 + 4 * (ch))
#define R_CYC(ch)           (0x060 + 0x10 * (ch))
#define R_HIGH(ch)          (R_CYC(ch) + 0x4)
#define R_NUM(ch)           (R_CYC(ch) + 0x8)
/* 0xc of every cyc/high/num group is a hole */
#define R_PARAM_HOLE(ch)    (R_CYC(ch) + 0xc)

#define NR_CHANNELS         16

/* pwm_en: bit n enables channel n, bit 16 + n disables it */
#define EN(ch)              BIT(ch)
#define DIS(ch)             BIT(16 + (ch))

/* pwmN_ctrl bits */
#define CTRL_DMA_EN         BIT(0)
#define CTRL_MODE           BIT(1)
#define CTRL_CMP            BIT(2)
#define CTRL_POL            BIT(3)

/* intr_*: bit 2n is the start, bit 2n + 1 the end interrupt of channel n */
#define START_IRQ(ch)       BIT(2 * (ch))
#define END_IRQ(ch)         BIT(2 * (ch) + 1)

/* Model default, see LINKEDSEMI_PWM_CLK_HZ */
#define PWM_CLK_HZ          37037000

static QTestState *pwm_qtest_init(void)
{
    /*
     * The model drives its start interrupt from a QEMU_CLOCK_VIRTUAL timer, so
     * qtest_clock_step() makes the cadence deterministic.
     */
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

static uint32_t pwm_read(QTestState *qts, unsigned int offset)
{
    return qtest_readl(qts, PWM_BASE + offset);
}

static void pwm_write(QTestState *qts, unsigned int offset, uint32_t value)
{
    qtest_writel(qts, PWM_BASE + offset, value);
}

static uint32_t plic_pending(QTestState *qts)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (PWM_IRQ / 32));
}

static bool plic_asserted(QTestState *qts)
{
    return plic_pending(qts) & BIT(PWM_IRQ % 32);
}

/* Start interrupt period of one channel, as the model computes it. */
static int64_t start_period_ns(uint32_t cyc, uint32_t pre_div, uint32_t num,
                               bool updown)
{
    uint64_t ticks = (uint64_t)cyc * (pre_div + 1) * MAX(num, 1);

    if (updown) {
        ticks *= 2;
    }
    return ticks * NANOSECONDS_PER_SECOND / PWM_CLK_HZ;
}

/* Every register starts at zero (UM 3.32.2: all reset values are 0). */
static void test_reset_values(void)
{
    QTestState *qts = pwm_qtest_init();
    int ch;

    g_assert_cmphex(pwm_read(qts, R_EN), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_PRE_DIV), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_INTR_MSK), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_INTR_CLR), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_INTR_STT), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);

    for (ch = 0; ch < NR_CHANNELS; ch++) {
        g_assert_cmphex(pwm_read(qts, R_CTRL(ch)), ==, 0);
        g_assert_cmphex(pwm_read(qts, R_CYC(ch)), ==, 0);
        g_assert_cmphex(pwm_read(qts, R_HIGH(ch)), ==, 0);
        g_assert_cmphex(pwm_read(qts, R_NUM(ch)), ==, 0);
    }

    qtest_quit(qts);
}

/*
 * pwm_en: writing 1 to bit n enables channel n, writing 1 to bit 16 + n
 * disables it.  The disable strobe reads back as 0, and writing 0 to an
 * enable bit does not clear it (write-1-to-set).
 */
static void test_en_strobe(void)
{
    QTestState *qts = pwm_qtest_init();

    pwm_write(qts, R_EN, EN(0) | EN(3));
    g_assert_cmphex(pwm_read(qts, R_EN), ==, EN(0) | EN(3));

    /* a zero write keeps the enables, and 31:16 stay zero */
    pwm_write(qts, R_EN, 0);
    g_assert_cmphex(pwm_read(qts, R_EN), ==, EN(0) | EN(3));

    /* the disable strobe clears exactly one channel */
    pwm_write(qts, R_EN, pwm_read(qts, R_EN) | DIS(0));
    g_assert_cmphex(pwm_read(qts, R_EN), ==, EN(3));

    /* disable wins over an enable of the same channel in one write */
    pwm_write(qts, R_EN, EN(3) | EN(5) | DIS(3));
    g_assert_cmphex(pwm_read(qts, R_EN), ==, EN(5));

    qtest_quit(qts);
}

/* ctrl / cyc / high / num are per channel storage with documented widths. */
static void test_channel_registers(void)
{
    QTestState *qts = pwm_qtest_init();
    int ch;

    for (ch = 0; ch < NR_CHANNELS; ch++) {
        pwm_write(qts, R_CTRL(ch), 0xf);
        pwm_write(qts, R_CYC(ch), 0x1000 + ch);
        pwm_write(qts, R_HIGH(ch), 0x0800 + ch);
        pwm_write(qts, R_NUM(ch), 7 + ch);
    }

    for (ch = 0; ch < NR_CHANNELS; ch++) {
        g_assert_cmphex(pwm_read(qts, R_CTRL(ch)), ==, 0xf);
        g_assert_cmphex(pwm_read(qts, R_CYC(ch)), ==, 0x1000 + ch);
        g_assert_cmphex(pwm_read(qts, R_HIGH(ch)), ==, 0x0800 + ch);
        g_assert_cmphex(pwm_read(qts, R_NUM(ch)), ==, 7 + ch);
    }

    /* reserved bits do not stick: ctrl is 4 bits, cyc/high 16, num 8 */
    pwm_write(qts, R_CTRL(1), 0xffffffff);
    pwm_write(qts, R_CYC(1), 0xffffffff);
    pwm_write(qts, R_HIGH(1), 0xffffffff);
    pwm_write(qts, R_NUM(1), 0xffffffff);
    g_assert_cmphex(pwm_read(qts, R_CTRL(1)), ==, 0xf);
    g_assert_cmphex(pwm_read(qts, R_CYC(1)), ==, 0xffff);
    g_assert_cmphex(pwm_read(qts, R_HIGH(1)), ==, 0xffff);
    g_assert_cmphex(pwm_read(qts, R_NUM(1)), ==, 0xff);

    qtest_quit(qts);
}

/*
 * Holes inside the 4 KiB window and the read-only registers behave as the UM
 * describes: reads return 0 and writes are dropped.
 */
static void test_holes_and_read_only(void)
{
    QTestState *qts = pwm_qtest_init();

    /* 0x008 / 0x00c and the 0xc slot of every param group are not registers */
    g_assert_cmphex(pwm_read(qts, 0x008), ==, 0);
    g_assert_cmphex(pwm_read(qts, 0x00c), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_PARAM_HOLE(0)), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_PARAM_HOLE(NR_CHANNELS - 1)), ==, 0);

    /* writes into a hole are dropped, the neighbours keep working */
    pwm_write(qts, 0x008, 0xdeadbeef);
    pwm_write(qts, R_PARAM_HOLE(2), 0xdeadbeef);
    g_assert_cmphex(pwm_read(qts, 0x008), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_PARAM_HOLE(2)), ==, 0);
    pwm_write(qts, R_HIGH(2), 0x1234);
    g_assert_cmphex(pwm_read(qts, R_HIGH(2)), ==, 0x1234);

    /* intr_stt / intr_raw are read-only */
    pwm_write(qts, R_INTR_RAW, 0xffffffff);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);
    pwm_write(qts, R_INTR_STT, 0xffffffff);
    g_assert_cmphex(pwm_read(qts, R_INTR_STT), ==, 0);

    qtest_quit(qts);
}

/*
 * intr_msk, intr_stt (= raw & msk) and the write-1-to-clear intr_clr, plus
 * the level sensitive IRQ line.  An end interrupt is used as the source
 * because it is raised synchronously by a register write.
 */
static void test_interrupt_registers(void)
{
    QTestState *qts = pwm_qtest_init();

    /* run channel 7, masked: the event is latched but no IRQ is signalled */
    pwm_write(qts, R_CYC(7), 1000);
    pwm_write(qts, R_EN, EN(7));
    g_assert_cmphex(pwm_read(qts, R_EN), ==, EN(7));

    pwm_write(qts, R_EN, pwm_read(qts, R_EN) | DIS(7));
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, END_IRQ(7));
    g_assert_cmphex(pwm_read(qts, R_INTR_STT), ==, 0);
    g_assert_false(plic_asserted(qts));

    /* unmasking turns the latched bit into a asserted IRQ */
    pwm_write(qts, R_INTR_MSK, END_IRQ(7));
    g_assert_cmphex(pwm_read(qts, R_INTR_STT), ==, END_IRQ(7));
    g_assert_true(plic_asserted(qts));

    /* intr_clr is write-1-to-clear and reads as 0 */
    g_assert_cmphex(pwm_read(qts, R_INTR_CLR), ==, 0);
    pwm_write(qts, R_INTR_CLR, END_IRQ(7));
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_INTR_STT), ==, 0);
    g_assert_false(plic_asserted(qts));

    /* interrupt state has 2 bits per channel, all 32 bits implemented */
    pwm_write(qts, R_INTR_MSK, 0xa5a5a5a5);
    g_assert_cmphex(pwm_read(qts, R_INTR_MSK), ==, 0xa5a5a5a5);

    qtest_quit(qts);
}


/* The start interrupt fires one full period after enabling, not before. */
static void test_start_irq_period(void)
{
    QTestState *qts = pwm_qtest_init();
    int64_t period = start_period_ns(1000, 0, 1, false);

    pwm_write(qts, R_CYC(2), 1000);
    pwm_write(qts, R_INTR_MSK, START_IRQ(2));
    pwm_write(qts, R_EN, EN(2));

    qtest_clock_step(qts, period - 1000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);
    g_assert_false(plic_asserted(qts));

    qtest_clock_step(qts, 2000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, START_IRQ(2));
    g_assert_cmphex(pwm_read(qts, R_INTR_STT), ==, START_IRQ(2));
    g_assert_true(plic_asserted(qts));

    qtest_quit(qts);
}

/* The cadence repeats: after clearing, the next period raises the bit again. */
static void test_start_irq_repeats(void)
{
    QTestState *qts = pwm_qtest_init();
    int64_t period = start_period_ns(1000, 0, 1, false);

    pwm_write(qts, R_CYC(4), 1000);
    pwm_write(qts, R_INTR_MSK, START_IRQ(4));
    pwm_write(qts, R_EN, EN(4));

    /* first tick at t0 + period */
    qtest_clock_step(qts, period + 1000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, START_IRQ(4));

    /* the next one is due at t0 + 2 * period, which is period - 1000 away */
    pwm_write(qts, R_INTR_CLR, START_IRQ(4));
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);
    g_assert_false(plic_asserted(qts));

    qtest_clock_step(qts, period - 2000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);
    qtest_clock_step(qts, 3000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, START_IRQ(4));
    g_assert_true(plic_asserted(qts));

    qtest_quit(qts);
}

/* Disabling a running channel stops the cadence and raises its end event. */
static void test_disable_stops_and_ends(void)
{
    QTestState *qts = pwm_qtest_init();
    int64_t period = start_period_ns(1000, 0, 1, false);

    pwm_write(qts, R_CYC(6), 1000);
    pwm_write(qts, R_INTR_MSK, START_IRQ(6) | END_IRQ(6));
    pwm_write(qts, R_EN, EN(6));

    qtest_clock_step(qts, period + 1000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, START_IRQ(6));
    pwm_write(qts, R_INTR_CLR, START_IRQ(6));

    /* "triggered when PWMN stops to output": synchronous with the disable */
    pwm_write(qts, R_EN, pwm_read(qts, R_EN) | DIS(6));
    g_assert_cmphex(pwm_read(qts, R_EN), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, END_IRQ(6));
    g_assert_cmphex(pwm_read(qts, R_INTR_STT), ==, END_IRQ(6));
    g_assert_true(plic_asserted(qts));

    /* a stopped channel never ticks again */
    pwm_write(qts, R_INTR_CLR, END_IRQ(6));
    qtest_clock_step(qts, 3 * period);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);

    qtest_quit(qts);
}


/* pwm_pre_div + 1 divides pwm_apb_clk, so it stretches the cadence. */
static void test_prescaler_scales_period(void)
{
    QTestState *qts = pwm_qtest_init();
    int64_t plain = start_period_ns(1000, 0, 1, false);
    int64_t scaled = start_period_ns(1000, 3, 1, false);

    pwm_write(qts, R_PRE_DIV, 3);
    g_assert_cmphex(pwm_read(qts, R_PRE_DIV), ==, 3);

    pwm_write(qts, R_CYC(1), 1000);
    pwm_write(qts, R_INTR_MSK, START_IRQ(1));
    pwm_write(qts, R_EN, EN(1));

    /* one undivided period is not enough any more */
    qtest_clock_step(qts, plain + 1000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);

    qtest_clock_step(qts, scaled);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, START_IRQ(1));

    qtest_quit(qts);
}

/* ctrl.mode doubles the cycle (up/down counting), pwmN_num multiplies it. */
static void test_mode_and_num_scale_period(void)
{
    QTestState *qts = pwm_qtest_init();
    int64_t plain = start_period_ns(500, 0, 1, false);
    int64_t updown = start_period_ns(500, 0, 1, true);
    int64_t burst = start_period_ns(500, 0, 4, false);

    /* channel 0: up/down mode; the other ctrl bits are plain storage */
    pwm_write(qts, R_CTRL(0), CTRL_MODE | CTRL_POL);
    g_assert_cmphex(pwm_read(qts, R_CTRL(0)), ==, CTRL_MODE | CTRL_POL);
    pwm_write(qts, R_CYC(0), 500);
    pwm_write(qts, R_INTR_MSK, START_IRQ(0));
    pwm_write(qts, R_EN, EN(0));

    qtest_clock_step(qts, plain + 1000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW) & START_IRQ(0), ==, 0);
    qtest_clock_step(qts, updown);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW) & START_IRQ(0), ==,
                    START_IRQ(0));

    /* channel 1: pwm1_num = 4, so one start interrupt every 4 cycles */
    pwm_write(qts, R_NUM(1), 4);
    pwm_write(qts, R_CYC(1), 500);
    pwm_write(qts, R_INTR_MSK, START_IRQ(0) | START_IRQ(1));
    pwm_write(qts, R_EN, EN(1));

    pwm_write(qts, R_INTR_CLR, START_IRQ(1));
    qtest_clock_step(qts, plain + 1000);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW) & START_IRQ(1), ==, 0);
    qtest_clock_step(qts, burst);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW) & START_IRQ(1), ==,
                    START_IRQ(1));

    qtest_quit(qts);
}

/*
 * cyc = 0 means the channel produces no output at all: it can be enabled, but
 * neither the start cadence nor the end event happens.
 */
static void test_cyc_zero_no_output(void)
{
    QTestState *qts = pwm_qtest_init();

    pwm_write(qts, R_INTR_MSK, 0xffffffff);
    pwm_write(qts, R_EN, EN(9));
    g_assert_cmphex(pwm_read(qts, R_EN), ==, EN(9));

    qtest_clock_step(qts, 10 * start_period_ns(1000, 0, 1, false));
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);

    pwm_write(qts, R_EN, DIS(9));
    g_assert_cmphex(pwm_read(qts, R_EN), ==, 0);
    g_assert_cmphex(pwm_read(qts, R_INTR_RAW), ==, 0);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-pwm/reset-values", test_reset_values);
    qtest_add_func("/riscv/linkedsemi-pwm/en-strobe", test_en_strobe);
    qtest_add_func("/riscv/linkedsemi-pwm/channel-registers",
                   test_channel_registers);
    qtest_add_func("/riscv/linkedsemi-pwm/holes-and-read-only",
                   test_holes_and_read_only);
    qtest_add_func("/riscv/linkedsemi-pwm/interrupt-registers",
                   test_interrupt_registers);
    qtest_add_func("/riscv/linkedsemi-pwm/start-irq-period",
                   test_start_irq_period);
    qtest_add_func("/riscv/linkedsemi-pwm/start-irq-repeats",
                   test_start_irq_repeats);
    qtest_add_func("/riscv/linkedsemi-pwm/disable-stops-and-ends",
                   test_disable_stops_and_ends);
    qtest_add_func("/riscv/linkedsemi-pwm/prescaler-scales-period",
                   test_prescaler_scales_period);
    qtest_add_func("/riscv/linkedsemi-pwm/mode-and-num-scale-period",
                   test_mode_and_num_scale_period);
    qtest_add_func("/riscv/linkedsemi-pwm/cyc-zero-no-output",
                   test_cyc_zero_no_output);

    return g_test_run();
}

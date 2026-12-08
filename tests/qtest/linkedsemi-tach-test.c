/*
 * QTests for the Linkedsemi FAN_TACH ("cap") controller (CMU910PIX).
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
 * The manual calls the block "cap", the qdev type is linkedsemi-tach.
 */
#define TACH_BASE           0x0000000042121000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define TACH_IRQ            130

/* Register offsets (CMU910 UM 3.33.2, p.4009-4023) */
#define R_PRE_DIV           0x004
#define R_CNT_EN            0x008
#define R_INTR1_MSK         0x010
#define R_INTR1_CLR         0x014
#define R_INTR1_STT         0x018
#define R_INTR1_RAW         0x01c
#define R_INTR2_MSK         0x020
#define R_INTR2_CLR         0x024
#define R_INTR2_STT         0x028
#define R_INTR2_RAW         0x02c
#define R_CTRL(ch)          (0x030 + 4 * (ch))
#define R_HIGH(ch)          (0x070 + 8 * (ch))
#define R_LOW(ch)           (R_HIGH(ch) + 0x4)

#define NR_CHANNELS         16
#define INTR_BANK_MASK      0xffffff

/* Within a bank: bit n end, bit n + 8 high pulse error, n + 16 low error */
#define END_IRQ(ch)         BIT((ch) % 8)
#define ERR_HIGH_IRQ(ch)    BIT((ch) % 8 + 8)
#define ERR_LOW_IRQ(ch)     BIT((ch) % 8 + 16)

/* tachN_ctrl bits */
#define CTRL_EN             BIT(0)
#define CTRL_MODE           BIT(1)

/* Model constants: LINKEDSEMI_TACH_CLK_HZ and LINKEDSEMI_TACH_SAMPLE_NS */
#define TACH_CLK_HZ         37037000
#define SAMPLE_NS           (10 * 1000 * 1000)

static QTestState *tach_qtest_init(void)
{
    /* no fan attached: fan-rpm keeps its default of 0 */
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

static QTestState *tach_fan_qtest_init(uint32_t rpm, uint32_t duty)
{
    g_autofree char *args =
        g_strdup_printf("-M linkedsemi_c -m 256M -display none -serial none "
                        "-global linkedsemi-tach.fan-rpm=%u "
                        "-global linkedsemi-tach.fan-duty=%u", rpm, duty);

    return qtest_init(args);
}

static uint32_t tach_read(QTestState *qts, unsigned int offset)
{
    return qtest_readl(qts, TACH_BASE + offset);
}

static void tach_write(QTestState *qts, unsigned int offset, uint32_t value)
{
    qtest_writel(qts, TACH_BASE + offset, value);
}

static bool plic_asserted(QTestState *qts)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (TACH_IRQ / 32)) &
           BIT(TACH_IRQ % 32);
}

/* One whole tach pulse (high + low) in capture ticks, as the model sees it. */
static uint32_t pulse_ticks(uint32_t rpm, uint32_t pre_div)
{
    return (uint32_t)(60ULL * TACH_CLK_HZ /
                      ((uint64_t)rpm * 2 * (pre_div + 1)));
}

/* Every register starts at zero (UM 3.33.2: all reset values are 0). */
static void test_reset_values(void)
{
    QTestState *qts = tach_qtest_init();
    int ch;

    g_assert_cmphex(tach_read(qts, R_PRE_DIV), ==, 0);
    g_assert_cmphex(tach_read(qts, R_CNT_EN), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR1_MSK), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR1_CLR), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR1_STT), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR2_MSK), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR2_CLR), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR2_STT), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR2_RAW), ==, 0);

    for (ch = 0; ch < NR_CHANNELS; ch++) {
        g_assert_cmphex(tach_read(qts, R_CTRL(ch)), ==, 0);
        g_assert_cmphex(tach_read(qts, R_HIGH(ch)), ==, 0);
        g_assert_cmphex(tach_read(qts, R_LOW(ch)), ==, 0);
    }

    qtest_quit(qts);
}

/* ctrl is 2 bits wide per channel, the capture registers are read only. */
static void test_ctrl_and_read_only(void)
{
    QTestState *qts = tach_qtest_init();

    tach_write(qts, R_CTRL(0), 0xffffffff);
    g_assert_cmphex(tach_read(qts, R_CTRL(0)), ==, CTRL_EN | CTRL_MODE);

    tach_write(qts, R_CTRL(15), CTRL_EN);
    g_assert_cmphex(tach_read(qts, R_CTRL(15)), ==, CTRL_EN);
    g_assert_cmphex(tach_read(qts, R_CTRL(14)), ==, 0);

    /* tachN_high / tachN_low cannot be written */
    tach_write(qts, R_HIGH(3), 0x1234);
    tach_write(qts, R_LOW(3), 0x5678);
    g_assert_cmphex(tach_read(qts, R_HIGH(3)), ==, 0);
    g_assert_cmphex(tach_read(qts, R_LOW(3)), ==, 0);

    /* pre_div is 8 bit, cnt_en is a single bit */
    tach_write(qts, R_PRE_DIV, 0x1ff);
    g_assert_cmphex(tach_read(qts, R_PRE_DIV), ==, 0xff);
    tach_write(qts, R_CNT_EN, 0xffffffff);
    g_assert_cmphex(tach_read(qts, R_CNT_EN), ==, 1);

    qtest_quit(qts);
}

/* Two banks of 24 bits: mask is rw, clear is a strobe, stt/raw are ro. */
static void test_interrupt_registers(void)
{
    QTestState *qts = tach_qtest_init();

    tach_write(qts, R_INTR1_MSK, 0xffffffff);
    g_assert_cmphex(tach_read(qts, R_INTR1_MSK), ==, INTR_BANK_MASK);
    tach_write(qts, R_INTR2_MSK, 0x5a5a5a5a);
    g_assert_cmphex(tach_read(qts, R_INTR2_MSK), ==, 0x5a5a5a);

    /* intrN_clr reads back 0 */
    g_assert_cmphex(tach_read(qts, R_INTR1_CLR), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR2_CLR), ==, 0);

    /* intrN_stt / intrN_raw cannot be written */
    tach_write(qts, R_INTR1_RAW, 0xffffffff);
    tach_write(qts, R_INTR1_STT, 0xffffffff);
    tach_write(qts, R_INTR2_RAW, 0xffffffff);
    tach_write(qts, R_INTR2_STT, 0xffffffff);
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR1_STT), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR2_RAW), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR2_STT), ==, 0);

    qtest_quit(qts);
}


/* One sample fills high/low and raises end for every enabled channel. */
static void test_capture(void)
{
    QTestState *qts = tach_fan_qtest_init(3000, 50);
    uint32_t pulse = pulse_ticks(3000, 36);

    g_assert_cmpuint(pulse, ==, 10010);

    tach_write(qts, R_PRE_DIV, 36);
    tach_write(qts, R_INTR1_MSK, END_IRQ(0));
    tach_write(qts, R_CNT_EN, 1);
    tach_write(qts, R_CTRL(0), CTRL_EN);

    /* nothing happens before the first sample period elapses */
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);
    g_assert_false(plic_asserted(qts));

    qtest_clock_step(qts, SAMPLE_NS);

    g_assert_cmphex(tach_read(qts, R_HIGH(0)), ==, pulse / 2);
    g_assert_cmphex(tach_read(qts, R_LOW(0)), ==, pulse - pulse / 2);
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, END_IRQ(0));
    g_assert_cmphex(tach_read(qts, R_INTR1_STT), ==, END_IRQ(0));
    g_assert_true(plic_asserted(qts));

    /* write 1 to clear, bits written as 0 are left alone */
    tach_write(qts, R_INTR1_CLR, END_IRQ(0));
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);
    g_assert_false(plic_asserted(qts));

    qtest_quit(qts);
}

/* fan-duty splits the pulse but never changes high + low. */
static void test_capture_duty(void)
{
    QTestState *qts = tach_fan_qtest_init(3000, 30);

    tach_write(qts, R_PRE_DIV, 36);
    tach_write(qts, R_CNT_EN, 1);
    tach_write(qts, R_CTRL(0), CTRL_EN);
    qtest_clock_step(qts, SAMPLE_NS);

    g_assert_cmphex(tach_read(qts, R_HIGH(0)), ==, 3003);
    g_assert_cmphex(tach_read(qts, R_LOW(0)), ==, 7007);
    g_assert_cmpuint(tach_read(qts, R_HIGH(0)) + tach_read(qts, R_LOW(0)),
                     ==, 10010);

    qtest_quit(qts);
}

/* fan-duty defaults to 50, i.e. the old square wave behaviour. */
static void test_default_duty(void)
{
    QTestState *qts =
        qtest_init("-M linkedsemi_c -m 256M -display none -serial none "
                   "-global linkedsemi-tach.fan-rpm=1000");

    tach_write(qts, R_PRE_DIV, 36);
    tach_write(qts, R_CNT_EN, 1);
    tach_write(qts, R_CTRL(1), CTRL_EN);
    qtest_clock_step(qts, SAMPLE_NS);

    /* 1000 rpm -> 30030 ticks per pulse, split evenly */
    g_assert_cmphex(tach_read(qts, R_HIGH(1)), ==, 15015);
    g_assert_cmphex(tach_read(qts, R_LOW(1)), ==, 15015);

    qtest_quit(qts);
}

/* A half pulse wider than 16 bits raises err_low instead of end. */
static void test_capture_error_low(void)
{
    QTestState *qts = tach_fan_qtest_init(50, 10);

    tach_write(qts, R_PRE_DIV, 36);
    tach_write(qts, R_INTR1_MSK, ERR_LOW_IRQ(0) | END_IRQ(0));
    tach_write(qts, R_CNT_EN, 1);
    tach_write(qts, R_CTRL(0), CTRL_EN);
    qtest_clock_step(qts, SAMPLE_NS);

    /* 600600 ticks per pulse: high = 60060 fits, low = 540540 does not */
    g_assert_cmphex(tach_read(qts, R_HIGH(0)), ==, 60060);
    g_assert_cmphex(tach_read(qts, R_LOW(0)), ==, 0xffff);
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, ERR_LOW_IRQ(0));
    g_assert_true(plic_asserted(qts));

    qtest_quit(qts);
}


/* Channels 8-15 live in the second interrupt bank, on the same IRQ line. */
static void test_bank2(void)
{
    QTestState *qts = tach_fan_qtest_init(3000, 50);

    tach_write(qts, R_PRE_DIV, 36);
    tach_write(qts, R_INTR2_MSK, END_IRQ(8));
    tach_write(qts, R_CNT_EN, 1);
    tach_write(qts, R_CTRL(8), CTRL_EN);
    qtest_clock_step(qts, SAMPLE_NS);

    /* bank 2 bit 0 is the end event of tach8 */
    g_assert_cmphex(tach_read(qts, R_INTR2_RAW), ==, BIT(0));
    g_assert_cmphex(tach_read(qts, R_INTR2_STT), ==, BIT(0));
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);
    g_assert_cmphex(tach_read(qts, R_HIGH(8)), ==, 5005);
    g_assert_true(plic_asserted(qts));

    tach_write(qts, R_INTR2_CLR, BIT(0));
    g_assert_false(plic_asserted(qts));

    qtest_quit(qts);
}

/* fan-rpm = 0 is the default: nothing is captured, as with no fan attached. */
static void test_no_fan(void)
{
    QTestState *qts = tach_qtest_init();

    tach_write(qts, R_PRE_DIV, 36);
    tach_write(qts, R_INTR1_MSK, INTR_BANK_MASK);
    tach_write(qts, R_CNT_EN, 1);
    tach_write(qts, R_CTRL(0), CTRL_EN);

    qtest_clock_step(qts, 10 * SAMPLE_NS);

    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);
    g_assert_cmphex(tach_read(qts, R_HIGH(0)), ==, 0);
    g_assert_cmphex(tach_read(qts, R_INTR1_STT), ==, 0);
    g_assert_false(plic_asserted(qts));

    qtest_quit(qts);
}

/* The mask gates the interrupt line, not the capture itself. */
static void test_mask_gates_irq(void)
{
    QTestState *qts = tach_fan_qtest_init(3000, 50);

    tach_write(qts, R_PRE_DIV, 36);
    tach_write(qts, R_CNT_EN, 1);
    tach_write(qts, R_CTRL(0), CTRL_EN);
    qtest_clock_step(qts, SAMPLE_NS);

    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, END_IRQ(0));
    g_assert_cmphex(tach_read(qts, R_INTR1_STT), ==, 0);
    g_assert_false(plic_asserted(qts));

    /* unmasking turns the latched bit into an asserted line at once */
    tach_write(qts, R_INTR1_MSK, END_IRQ(0));
    g_assert_cmphex(tach_read(qts, R_INTR1_STT), ==, END_IRQ(0));
    g_assert_true(plic_asserted(qts));

    qtest_quit(qts);
}

/* Sampling runs only while both cnt_en and tachN_en are set. */
static void test_sample_needs_enables(void)
{
    QTestState *qts = tach_fan_qtest_init(3000, 50);

    tach_write(qts, R_PRE_DIV, 36);

    /* no channel enabled yet */
    tach_write(qts, R_CNT_EN, 1);
    qtest_clock_step(qts, 2 * SAMPLE_NS);
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);

    /* channel enabled but the global counter is off */
    tach_write(qts, R_CNT_EN, 0);
    tach_write(qts, R_CTRL(0), CTRL_EN);
    qtest_clock_step(qts, 2 * SAMPLE_NS);
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, 0);

    /* both on: the next sample captures */
    tach_write(qts, R_CNT_EN, 1);
    qtest_clock_step(qts, SAMPLE_NS);
    g_assert_cmphex(tach_read(qts, R_INTR1_RAW), ==, END_IRQ(0));

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-tach/reset-values", test_reset_values);
    qtest_add_func("/riscv/linkedsemi-tach/ctrl-and-read-only",
                   test_ctrl_and_read_only);
    qtest_add_func("/riscv/linkedsemi-tach/interrupt-registers",
                   test_interrupt_registers);
    qtest_add_func("/riscv/linkedsemi-tach/capture", test_capture);
    qtest_add_func("/riscv/linkedsemi-tach/capture-duty", test_capture_duty);
    qtest_add_func("/riscv/linkedsemi-tach/default-duty", test_default_duty);
    qtest_add_func("/riscv/linkedsemi-tach/capture-error-low",
                   test_capture_error_low);
    qtest_add_func("/riscv/linkedsemi-tach/bank2", test_bank2);
    qtest_add_func("/riscv/linkedsemi-tach/no-fan", test_no_fan);
    qtest_add_func("/riscv/linkedsemi-tach/mask-gates-irq",
                   test_mask_gates_irq);
    qtest_add_func("/riscv/linkedsemi-tach/sample-needs-enables",
                   test_sample_needs_enables);

    return g_test_run();
}


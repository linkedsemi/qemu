/*
 * QTests for the Linkedsemi CMU910PIX ADC controller.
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
#include "libqtest.h"

/* Addresses and IRQs mirror hw/riscv/linkedsemi_c.c. */
#define ADC0_BASE            0x000000006050B000ULL
#define ADC1_BASE            0x000000006050C000ULL
#define ADC2_BASE            0x000000006050D000ULL
#define PLIC_PENDING_BASE    0x0000004000001000ULL
/* c908 interrupt numbers; see hw/riscv/linkedsemi_c.c. */
#define ADC0_IRQ             141
#define ADC1_IRQ             168
#define ADC2_IRQ             182

/* Register offsets. */
#define R_ADCH               0x000
#define R_ADR                0x004
#define R_AMIC_CTRL          0x008
#define R_MISC               0x00C
#define R_TSMP               0x010
#define R_AWD                0x014
#define R_AWD_H              0x018
#define R_AWD_L              0x01C
#define R_INJ_OFF00          0x020
#define R_INJ_OFF01          0x024
#define R_INJ_OFF02          0x028
#define R_INJ_OFF03          0x02C
#define R_FIF_CTRL0          0x030
#define R_REG_CTRL0          0x034
#define R_REG_CTRL1          0x038
#define R_INJ_CTRL           0x03C
#define R_RSI_CTRL           0x040
#define R_FIF_CTRL1          0x044
#define R_DISC_CTRL          0x048
#define R_MISC_CTRL          0x04C
#define R_TRIG               0x050
#define R_CLK_CFG            0x054
#define R_BYP_CFG            0x058
#define R_CH_CFG             0x05C
#define R_INTR_MSK           0x060
#define R_INTR_CLR           0x064
#define R_INTR_STAT          0x068
#define R_INTR_RAW           0x06C
#define R_REG_DAT00          0x070
#define R_INJ_DAT00          0x0B0
#define R_FIF_DAT            0x0C0
#define R_FIFO_FLVL          0x0C4
#define R_STAT               0x0C8

/* Misc_ctrl bits */
#define MISC_CTRL_ADC_EN     (1u << 0)
#define MISC_CTRL_DATA_ALIGN (1u << 8)
#define MISC_CTRL_RES(r)     ((uint32_t)(r) << 4)

/* Interrupt bits */
#define INTR_AWDL            (1u << 0)
#define INTR_AWDH            (1u << 1)
#define INTR_REG_END         (1u << 2)
#define INTR_INJ_END         (1u << 3)
#define INTR_FIF_END         (1u << 4)
#define INTR_FIF_OVR         (1u << 5)

#define TRIG_REG             (1u << 0)
#define TRIG_INJ             (1u << 4)
#define TRIG_FIF             (1u << 8)

static uint32_t adc_readl(QTestState *qts, uint64_t base, uint32_t off)
{
    return qtest_readl(qts, base + off);
}

static void adc_writel(QTestState *qts, uint64_t base, uint32_t off,
                       uint32_t value)
{
    qtest_writel(qts, base + off, value);
}

static bool plic_pending(QTestState *qts, int irq)
{
    uint32_t word = qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32));

    return word & (1u << (irq % 32));
}

/*
 * Give every channel a distinct value so scan sequences can be checked.
 * -global applies to all three instances.
 */
static QTestState *adc_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none "
                      "-nodefaults "
                      "-global linkedsemi-adc.channel0=0x100 "
                      "-global linkedsemi-adc.channel1=0x200 "
                      "-global linkedsemi-adc.channel2=0x300 "
                      "-global linkedsemi-adc.channel3=0x400 "
                      "-global linkedsemi-adc.channel4=0x500 "
                      "-global linkedsemi-adc.channel5=0x600 "
                      "-global linkedsemi-adc.channel6=0x700 "
                      "-global linkedsemi-adc.channel7=0x800 "
                      "-global linkedsemi-adc.channel8=0x900 "
                      "-global linkedsemi-adc.channel9=0xa00 "
                      "-global linkedsemi-adc.channel10=0xb00 "
                      "-global linkedsemi-adc.channel11=0xc00 "
                      "-global linkedsemi-adc.channel12=0xd00 "
                      "-global linkedsemi-adc.channel13=0xe00 "
                      "-global linkedsemi-adc.channel14=0xf00 "
                      "-global linkedsemi-adc.channel15=0xfff");
}

static void test_reset_values(void)
{
    QTestState *qts = adc_qtest_init();

    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_ADCH), ==, 0x80000000);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_ADR), ==, 0x0090a1c0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_AMIC_CTRL), ==, 0x0000023e);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_MISC), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_MISC_CTRL), ==, 0x30);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_AWD_H), ==, 0xfff);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_AWD_L), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_MSK), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_STAT), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIFO_FLVL), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_STAT), ==, 0);

    /* Every data register starts at zero. */
    for (int i = 0; i < 16; i++) {
        g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00 + 4 * i), ==, 0);
    }
    for (int i = 0; i < 4; i++) {
        g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INJ_DAT00 + 4 * i), ==, 0);
    }

    qtest_quit(qts);
}

static void test_register_masks(void)
{
    QTestState *qts = adc_qtest_init();
    static const struct {
        uint32_t off;
        uint32_t expected;
    } masked[] = {
        { R_ADCH,      0xffff0100 },
        { R_ADR,       0x00ffffff },
        { R_AMIC_CTRL, 0x0000ffff },
        { R_MISC,      0xfffff117 },
        { R_TSMP,      0xffffffff },
        { R_AWD,       0x0000111f },
        { R_AWD_H,     0x00000fff },
        { R_AWD_L,     0x00000fff },
        { R_INJ_OFF00, 0x00000fff },
        { R_INJ_OFF01, 0x00000fff },
        { R_INJ_OFF02, 0x00000fff },
        { R_INJ_OFF03, 0x00000fff },
        { R_FIF_CTRL0, 0x0003ffff },
        { R_REG_CTRL0, 0xffffffff },
        { R_REG_CTRL1, 0xffffffff },
        { R_INJ_CTRL,  0x00f3ffff },
        { R_RSI_CTRL,  0x000000f1 },
        { R_FIF_CTRL1, 0x0000ffff },
        { R_DISC_CTRL, 0x00000f11 },
        { R_MISC_CTRL, 0x01ff7137 },
        { R_CLK_CFG,   0xffffffff },
        { R_BYP_CFG,   0xffffffff },
        { R_CH_CFG,    0xffffffff },
        { R_INTR_MSK,  0x000001ff },
    };
    static const uint32_t read_only[] = {
        R_INTR_STAT, R_INTR_RAW, R_REG_DAT00, R_INJ_DAT00,
        R_FIF_DAT, R_FIFO_FLVL, R_STAT,
    };

    for (int i = 0; i < ARRAY_SIZE(masked); i++) {
        adc_writel(qts, ADC0_BASE, masked[i].off, 0xffffffff);
        g_assert_cmphex(adc_readl(qts, ADC0_BASE, masked[i].off), ==,
                        masked[i].expected);
    }

    /* intr_clr is a write-only pulse. */
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, 0xffffffff);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_CLR), ==, 0);

    /* Read-only registers ignore writes. */
    for (int i = 0; i < ARRAY_SIZE(read_only); i++) {
        adc_writel(qts, ADC0_BASE, read_only[i], 0xffffffff);
        g_assert_cmphex(adc_readl(qts, ADC0_BASE, read_only[i]), ==, 0);
    }

    /* Reserved part of the 0x100 window reads as zero. */
    adc_writel(qts, ADC0_BASE, 0x0cc, 0xffffffff);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, 0x0cc), ==, 0);
    adc_writel(qts, ADC0_BASE, 0x0fc, 0xffffffff);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, 0x0fc), ==, 0);

    /*
     * The trigger register is also a write-only pulse.  This converts, so
     * do it last: the masked writes above left ADC_EN set.
     */
    adc_writel(qts, ADC0_BASE, R_TRIG, 0xffffffff);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_TRIG), ==, 0);

    qtest_quit(qts);
}

static void test_regular_scan(void)
{
    QTestState *qts = adc_qtest_init();

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    /* reg_seqlen = 2 -> three ranks; seq00/01/02 = channels 1/2/3 */
    adc_writel(qts, ADC0_BASE, R_INJ_CTRL, 2u << 20);
    adc_writel(qts, ADC0_BASE, R_REG_CTRL0, (1 << 0) | (2 << 4) | (3 << 8));

    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);

    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x200);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00 + 4), ==, 0x300);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00 + 8), ==, 0x400);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_TRIG), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, INTR_REG_END);
    /* Mask is clear, so the interrupt status stays quiet. */
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_STAT), ==, 0);

    adc_writel(qts, ADC0_BASE, R_INTR_CLR, INTR_REG_END);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, 0);

    qtest_quit(qts);
}

static void test_injection(void)
{
    QTestState *qts = adc_qtest_init();

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    /* inj_seqlen = 1 -> two ranks; inj_seq00/01 = channels 4/5 */
    adc_writel(qts, ADC0_BASE, R_INJ_CTRL, (1u << 16) | (4 << 0) | (5 << 4));
    adc_writel(qts, ADC0_BASE, R_INJ_OFF00, 0x10);
    adc_writel(qts, ADC0_BASE, R_INJ_OFF01, 0x20);

    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_INJ);

    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INJ_DAT00), ==, 0x510);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INJ_DAT00 + 4), ==, 0x620);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, INTR_INJ_END);

    qtest_quit(qts);
}

static void test_loop_fifo(void)
{
    QTestState *qts = adc_qtest_init();

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    /* fif_seqlen = 2 -> channels 6/7/8 */
    adc_writel(qts, ADC0_BASE, R_FIF_CTRL0,
               (2u << 16) | (6 << 0) | (7 << 4) | (8 << 8));

    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_FIF);

    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIFO_FLVL), ==, 3);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, INTR_FIF_END);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIF_DAT), ==, 0x700);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIF_DAT), ==, 0x800);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIF_DAT), ==, 0x900);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIFO_FLVL), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIF_DAT), ==, 0);

    /* Four channels twice fill the 8-entry FIFO; the third trip overruns. */
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, INTR_FIF_END);
    adc_writel(qts, ADC0_BASE, R_FIF_CTRL0,
               (3u << 16) | (9 << 0) | (10 << 4) | (11 << 8) | (12 << 12));
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_FIF);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_FIF);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIFO_FLVL), ==, 8);

    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_FIF);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIFO_FLVL), ==, 8);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW),
                    ==, (INTR_FIF_END | INTR_FIF_OVR));

    /* fifo_clr is a write-only pulse and empties the FIFO. */
    adc_writel(qts, ADC0_BASE, R_FIF_CTRL0, 1u << 20);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIFO_FLVL), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_FIF_CTRL0) & (1u << 20), ==, 0);

    qtest_quit(qts);
}

static void test_irq_and_mask(void)
{
    QTestState *qts = adc_qtest_init();

    /* ADC0: masked interrupt raises PLIC 141 until intr_clr. */
    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    adc_writel(qts, ADC0_BASE, R_INTR_MSK, INTR_REG_END);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);

    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_STAT), ==, INTR_REG_END);
    g_assert_true(plic_pending(qts, ADC0_IRQ));
    g_assert_false(plic_pending(qts, ADC1_IRQ));
    g_assert_false(plic_pending(qts, ADC2_IRQ));

    /* Masking after the fact hides the status and lowers the line. */
    adc_writel(qts, ADC0_BASE, R_INTR_MSK, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_STAT), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, INTR_REG_END);
    g_assert_false(plic_pending(qts, ADC0_IRQ));

    adc_writel(qts, ADC0_BASE, R_INTR_MSK, INTR_REG_END);
    g_assert_true(plic_pending(qts, ADC0_IRQ));
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, INTR_REG_END);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, 0);
    g_assert_false(plic_pending(qts, ADC0_IRQ));

    /* ADC1 and ADC2 have their own PLIC lines. */
    adc_writel(qts, ADC1_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    adc_writel(qts, ADC1_BASE, R_INTR_MSK, INTR_REG_END);
    adc_writel(qts, ADC1_BASE, R_TRIG, TRIG_REG);
    g_assert_true(plic_pending(qts, ADC1_IRQ));
    g_assert_false(plic_pending(qts, ADC0_IRQ));
    g_assert_false(plic_pending(qts, ADC2_IRQ));

    adc_writel(qts, ADC2_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    adc_writel(qts, ADC2_BASE, R_INTR_MSK, INTR_REG_END);
    adc_writel(qts, ADC2_BASE, R_TRIG, TRIG_REG);
    g_assert_true(plic_pending(qts, ADC2_IRQ));
    g_assert_true(plic_pending(qts, ADC1_IRQ));

    qtest_quit(qts);
}

static void test_awd(void)
{
    QTestState *qts = adc_qtest_init();

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));

    /* channel 0 = 0x100, high threshold 0x0ff -> awdh */
    adc_writel(qts, ADC0_BASE, R_AWD, (1u << 12) | (1u << 4) | 0);
    adc_writel(qts, ADC0_BASE, R_AWD_H, 0x0ff);
    adc_writel(qts, ADC0_BASE, R_REG_CTRL0, 0);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW),
                    ==, (INTR_REG_END | INTR_AWDH));
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, 0x1ff);

    /* channel 1 = 0x200, low threshold 0x300 -> awdl */
    adc_writel(qts, ADC0_BASE, R_AWD, (1u << 12) | (1u << 4) | 1);
    adc_writel(qts, ADC0_BASE, R_AWD_H, 0xfff);
    adc_writel(qts, ADC0_BASE, R_AWD_L, 0x300);
    adc_writel(qts, ADC0_BASE, R_REG_CTRL0, 1);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW),
                    ==, (INTR_REG_END | INTR_AWDL));
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, 0x1ff);

    /* awd_single channel 2 does not watch channel 0. */
    adc_writel(qts, ADC0_BASE, R_AWD, (1u << 12) | (1u << 4) | 2);
    adc_writel(qts, ADC0_BASE, R_REG_CTRL0, 0);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, INTR_REG_END);
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, 0x1ff);

    /* Regular AWD enable does not apply to injection conversions. */
    adc_writel(qts, ADC0_BASE, R_AWD, (1u << 12));
    adc_writel(qts, ADC0_BASE, R_AWD_H, 0x0ff);
    adc_writel(qts, ADC0_BASE, R_INJ_CTRL, (0u << 16) | 1);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_INJ);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, INTR_INJ_END);
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, 0x1ff);

    /* inj_awden enables it for injection conversions. */
    adc_writel(qts, ADC0_BASE, R_AWD, (1u << 8));
    adc_writel(qts, ADC0_BASE, R_AWD_H, 0x0ff);
    adc_writel(qts, ADC0_BASE, R_AWD_L, 0);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_INJ);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW),
                    ==, (INTR_INJ_END | INTR_AWDH));

    qtest_quit(qts);
}

static void test_format_and_disable(void)
{
    QTestState *qts = adc_qtest_init();

    adc_writel(qts, ADC0_BASE, R_REG_CTRL0, 0);

    /* channel 0 = 0x100, multiplied by 64/16/4/1. */
    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(0));
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x4000);

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(1));
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x1000);

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(2));
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x0400);

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x0100);

    /* data_align left-aligns the 12-bit result in the 16-bit register. */
    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_DATA_ALIGN | MISC_CTRL_RES(3));
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x1000);

    /* With adc_en = 0 a trigger is dropped and no data is written. */
    adc_writel(qts, ADC0_BASE, R_MISC_CTRL, 0);
    adc_writel(qts, ADC0_BASE, R_INTR_CLR, 0x1ff);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_INTR_RAW), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x1000);

    qtest_quit(qts);
}

static void test_instances_are_independent(void)
{
    QTestState *qts = adc_qtest_init();

    adc_writel(qts, ADC0_BASE, R_MISC_CTRL,
               MISC_CTRL_ADC_EN | MISC_CTRL_RES(3));
    adc_writel(qts, ADC1_BASE, R_MISC_CTRL, 0);
    adc_writel(qts, ADC2_BASE, R_MISC_CTRL, 0);
    adc_writel(qts, ADC0_BASE, R_REG_CTRL0, 0);
    adc_writel(qts, ADC0_BASE, R_TRIG, TRIG_REG);

    g_assert_cmphex(adc_readl(qts, ADC0_BASE, R_REG_DAT00), ==, 0x100);
    g_assert_cmphex(adc_readl(qts, ADC1_BASE, R_REG_DAT00), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC2_BASE, R_REG_DAT00), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC1_BASE, R_INTR_RAW), ==, 0);
    g_assert_cmphex(adc_readl(qts, ADC1_BASE, R_MISC_CTRL), ==, 0);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-adc/reset-values",
                   test_reset_values);
    qtest_add_func("/riscv/linkedsemi-adc/register-masks",
                   test_register_masks);
    qtest_add_func("/riscv/linkedsemi-adc/regular-scan",
                   test_regular_scan);
    qtest_add_func("/riscv/linkedsemi-adc/injection", test_injection);
    qtest_add_func("/riscv/linkedsemi-adc/loop-fifo", test_loop_fifo);
    qtest_add_func("/riscv/linkedsemi-adc/irq-and-mask", test_irq_and_mask);
    qtest_add_func("/riscv/linkedsemi-adc/awd", test_awd);
    qtest_add_func("/riscv/linkedsemi-adc/format-and-disable",
                   test_format_and_disable);
    qtest_add_func("/riscv/linkedsemi-adc/instances",
                   test_instances_are_independent);

    return g_test_run();
}

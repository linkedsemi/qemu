/*
 * QTests for the Linkedsemi_c NIST TRNG (UM V0.6 3.44, p.4902-4915).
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
 * The block lives on the linkedsemi_c machine; the addresses mirror
 * hw/riscv/linkedsemi_c.c.
 */
#define TRNG_BASE           0x0000000001112000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define TRNG_IRQ            142

/* Register offsets */
#define R_CTRL          0x000
#define R_MODE          0x004
#define R_SMODE         0x008
#define R_STAT          0x00c
#define R_IE            0x010
#define R_ISTAT         0x014
#define R_ALARMS        0x018
#define R_COREKIT_REL   0x01c
#define R_FEATURES      0x020
#define R_RAND(n)       (0x024 + 4 * (n))
#define R_NPA_DATA(n)   (0x034 + 4 * (n))
#define R_SEED(n)       (0x074 + 4 * (n))
#define R_IA_RDATA      0x0a4
#define R_IA_WDATA      0x0a8
#define R_IA_ADDR       0x0ac
#define R_IA_CMD        0x0b0
#define REG_END         0x0b4

/* CTRL.CMD */
#define CMD_NOP             0x0
#define CMD_GEN_NOISE       0x1
#define CMD_GEN_NONCE       0x2
#define CMD_CREATE_STATE    0x3
#define CMD_RENEW_STATE     0x4
#define CMD_REFRESH_ADDIN   0x5
#define CMD_GEN_RANDOM      0x6
#define CMD_ADVANCE_STATE   0x7
#define CMD_RUN_KAT         0x8
#define CMD_ZEROIZE         0xf

/* STAT bits */
#define STAT_BUSY           (1u << 31)
#define STAT_DRBG(x)        (((x) >> 7) & 0x3)
#define DRBG_NOT_INIT       0
#define DRBG_NS             1
#define DRBG_HOST           2

/* IE / ISTAT bits */
#define IE_GLBL         (1u << 31)
#define IST_DONE        (1u << 4)
#define IST_ALARMS      (1u << 3)
#define IST_NOISE_RDY   (1u << 2)
#define IST_KAT         (1u << 1)
#define IST_ZEROIZED    (1u << 0)

/* SMODE */
#define SMODE_NONCE         (1u << 0)
#define SMODE_SECURE_EN     (1u << 1)
#define SMODE_MAX_REJECTS   (0xa << 2)

/* ALARMS */
#define ALM_ILLEGAL_CMD_SEQ (1u << 4)

/* The model runs one command in LINKEDSEMI_TRNG_CMD_DELAY_NS (1 ms) */
#define CMD_STEP_NS     1000000

static QTestState *trng_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

/* Write CTRL and let the command complete */
static void trng_cmd(QTestState *qts, uint32_t cmd)
{
    qtest_writel(qts, TRNG_BASE + R_CTRL, cmd);
    qtest_clock_step(qts, CMD_STEP_NS);
}

static uint32_t trng_stat(QTestState *qts)
{
    return qtest_readl(qts, TRNG_BASE + R_STAT);
}

static bool trng_pending(QTestState *qts)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (TRNG_IRQ / 32)) &
           BIT(TRNG_IRQ % 32);
}

/* GEN_NOISE + CREATE_STATE: bring the DRBG from reset to S2 */
static void trng_instantiate(QTestState *qts)
{
    trng_cmd(qts, CMD_GEN_NOISE);
    trng_cmd(qts, CMD_CREATE_STATE);
}

static void test_reset_values(void)
{
    QTestState *qts = trng_qtest_init();

    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_MODE), ==, 0);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_SMODE), ==,
                    SMODE_MAX_REJECTS);
    g_assert_cmphex(trng_stat(qts), ==, 0);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_IE), ==, 0);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT), ==, 0);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ALARMS), ==, 0);
    /* coreKit "2.00a": EXT_ENUM = GA, EXT_VER = 0, REL_NUM = 0x200a */
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_COREKIT_REL), ==, 0x200a);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_FEATURES), ==, 0);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_RAND(0)), ==, 0);
    g_assert_false(trng_pending(qts));

    qtest_quit(qts);
}

/* The sequence ls_trng_probe() uses: GEN_NOISE then CREATE_STATE */
static void test_probe_sequence(void)
{
    QTestState *qts = trng_qtest_init();

    trng_cmd(qts, CMD_GEN_NOISE);
    /* test mode exposes the seed and reports NOISE_RDY */
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT),
                    ==, IST_DONE | IST_NOISE_RDY);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NOT_INIT);

    trng_cmd(qts, CMD_CREATE_STATE);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT) & IST_DONE,
                    ==, IST_DONE);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NS);
    /* the seed is one-shot: the registers are cleared once consumed */
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_SEED(0)), ==, 0);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_SEED(11)), ==, 0);

    /* re-probing an instantiated DRBG is legal (driver reload) */
    trng_instantiate(qts);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NS);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ALARMS), ==, 0);

    qtest_quit(qts);
}

/* ISTAT is write-one-to-clear, one bit at a time */
static void test_istat_w1c(void)
{
    QTestState *qts = trng_qtest_init();

    trng_cmd(qts, CMD_GEN_NOISE);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT),
                    ==, IST_DONE | IST_NOISE_RDY);

    qtest_writel(qts, TRNG_BASE + R_ISTAT, IST_DONE);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT),
                    ==, IST_NOISE_RDY);

    /* clearing bits that are not pending stays harmless */
    qtest_writel(qts, TRNG_BASE + R_ISTAT, 0xffffffff);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT), ==, 0);

    qtest_quit(qts);
}

static void test_gen_random_128bit(void)
{
    QTestState *qts = trng_qtest_init();
    uint32_t first[4], second[4];
    unsigned i;

    trng_instantiate(qts);

    trng_cmd(qts, CMD_GEN_RANDOM);
    for (i = 0; i < 4; i++) {
        first[i] = qtest_readl(qts, TRNG_BASE + R_RAND(i));
    }
    g_assert_true(first[0] | first[1] | first[2] | first[3]);

    trng_cmd(qts, CMD_GEN_RANDOM);
    for (i = 0; i < 4; i++) {
        second[i] = qtest_readl(qts, TRNG_BASE + R_RAND(i));
    }
    g_assert_true(memcmp(first, second, sizeof(first)) != 0);

    qtest_quit(qts);
}

/* One interrupt line, PLIC source 142, gated by IE.GLBL and IE.DONE */
static void test_irq_to_plic(void)
{
    QTestState *qts = trng_qtest_init();

    qtest_writel(qts, TRNG_BASE + R_IE, IE_GLBL | IST_DONE);
    g_assert_false(trng_pending(qts));

    trng_cmd(qts, CMD_NOP);
    g_assert_true(trng_pending(qts));

    qtest_writel(qts, TRNG_BASE + R_ISTAT, IST_DONE);
    g_assert_false(trng_pending(qts));

    qtest_quit(qts);
}

static void test_irq_gated_by_ie(void)
{
    QTestState *qts = trng_qtest_init();

    /* IE stays 0: the status bit is set but the line must stay low */
    trng_cmd(qts, CMD_NOP);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT) & IST_DONE,
                    ==, IST_DONE);
    g_assert_false(trng_pending(qts));

    /* per-source enable without GLBL is still masked */
    qtest_writel(qts, TRNG_BASE + R_IE, IST_DONE);
    g_assert_false(trng_pending(qts));

    qtest_quit(qts);
}

static void test_zeroize(void)
{
    QTestState *qts = trng_qtest_init();

    trng_instantiate(qts);
    trng_cmd(qts, CMD_GEN_RANDOM);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NS);

    qtest_writel(qts, TRNG_BASE + R_ISTAT, 0xffffffff);
    trng_cmd(qts, CMD_ZEROIZE);

    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT), ==, IST_ZEROIZED);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NOT_INIT);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_RAND(0)), ==, 0);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_SEED(0)), ==, 0);

    qtest_quit(qts);
}

/* GEN_RANDOM before CREATE_STATE is an illegal sequence: alarm + S4 */
static void test_illegal_sequence(void)
{
    QTestState *qts = trng_qtest_init();

    trng_cmd(qts, CMD_GEN_RANDOM);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ALARMS),
                    ==, ALM_ILLEGAL_CMD_SEQ);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ISTAT) & IST_ALARMS,
                    ==, IST_ALARMS);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NOT_INIT);

    /* S4 has only ZEROIZE (and NOP) as an exit: GEN_NOISE stays illegal */
    qtest_writel(qts, TRNG_BASE + R_ALARMS, 0xffffffff);
    trng_cmd(qts, CMD_GEN_NOISE);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ALARMS),
                    ==, ALM_ILLEGAL_CMD_SEQ);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NOT_INIT);

    /* ZEROIZE leaves S4 and the DRBG can be instantiated again */
    trng_cmd(qts, CMD_ZEROIZE);
    trng_instantiate(qts);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_NS);

    qtest_quit(qts);
}

/* GEN_NONCE needs SMODE.NONCE, and instantiates a host-seeded DRBG */
static void test_gen_nonce(void)
{
    QTestState *qts = trng_qtest_init();

    trng_cmd(qts, CMD_GEN_NONCE);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_ALARMS),
                    ==, ALM_ILLEGAL_CMD_SEQ);
    trng_cmd(qts, CMD_ZEROIZE);

    qtest_writel(qts, TRNG_BASE + R_SMODE, SMODE_NONCE);
    trng_cmd(qts, CMD_GEN_NONCE);
    trng_cmd(qts, CMD_CREATE_STATE);
    g_assert_cmphex(STAT_DRBG(trng_stat(qts)), ==, DRBG_HOST);
    /* STAT.NONCE_MODE mirrors SMODE.NONCE */
    g_assert_cmphex(trng_stat(qts) & BIT(5), ==, BIT(5));

    qtest_quit(qts);
}

static void test_seed_and_npa_rw(void)
{
    QTestState *qts = trng_qtest_init();
    unsigned i;

    for (i = 0; i < 12; i++) {
        qtest_writel(qts, TRNG_BASE + R_SEED(i), 0xa5a50000 + i);
        qtest_writel(qts, TRNG_BASE + R_NPA_DATA(i), 0x5a5a0000 + i);
    }
    for (i = 0; i < 12; i++) {
        g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_SEED(i)),
                        ==, 0xa5a50000 + i);
        g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_NPA_DATA(i)),
                        ==, 0x5a5a0000 + i);
    }

    /* the IAP window is storage only */
    qtest_writel(qts, TRNG_BASE + R_IA_ADDR, 0x3ff);
    qtest_writel(qts, TRNG_BASE + R_IA_WDATA, 0x11223344);
    qtest_writel(qts, TRNG_BASE + R_IA_CMD, 0x80000001);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_IA_ADDR), ==, 0x3ff);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_IA_WDATA), ==, 0x11223344);
    g_assert_cmphex(qtest_readl(qts, TRNG_BASE + R_IA_RDATA), ==, 0);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-trng/reset-values", test_reset_values);
    qtest_add_func("/riscv/linkedsemi-trng/probe-sequence",
                   test_probe_sequence);
    qtest_add_func("/riscv/linkedsemi-trng/istat-w1c", test_istat_w1c);
    qtest_add_func("/riscv/linkedsemi-trng/gen-random-128bit",
                   test_gen_random_128bit);
    qtest_add_func("/riscv/linkedsemi-trng/irq-to-plic", test_irq_to_plic);
    qtest_add_func("/riscv/linkedsemi-trng/irq-gated-by-ie",
                   test_irq_gated_by_ie);
    qtest_add_func("/riscv/linkedsemi-trng/zeroize", test_zeroize);
    qtest_add_func("/riscv/linkedsemi-trng/illegal-sequence",
                   test_illegal_sequence);
    qtest_add_func("/riscv/linkedsemi-trng/gen-nonce", test_gen_nonce);
    qtest_add_func("/riscv/linkedsemi-trng/seed-and-npa-rw",
                   test_seed_and_npa_rw);

    return g_test_run();
}

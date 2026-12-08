/*
 * QTests for the Linkedsemi I3C SDR-only controller.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "libqtest.h"

#define I3C_BASE            0x0000000001304000ULL
#define I3C_PLIC_IRQ        37

#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)

/* Register offsets */
#define R_CFGR              0x000
#define R_SCONFIG           0x004
#define R_SSTATUS           0x008
#define R_SCTRL             0x00c
#define R_SINTSET           0x010
#define R_SINTCLR           0x014
#define R_SINTMASKED        0x018
#define R_SERRWARN          0x01c
#define R_SDMACTRL          0x020
#define R_SDATACTRL         0x02c
#define R_DYNADDR           0x064
#define R_MAXLIMITS         0x068
#define R_PARTNO            0x06c
#define R_IDEXT             0x070
#define R_SVENDORID         0x074
#define R_STCCLOCK          0x078
#define R_TIMINGR0          0x080
#define R_TIMINGR1          0x084
#define R_TIMINGR2          0x088
#define R_CR                0x08c
#define R_SR                0x090
#define R_TDR               0x094
#define R_RDR               0x098
#define R_CCCMASK           0x10c
#define R_ERRWARNMASK       0x110
#define R_DEVR1             0x140
#define R_IER               0x150
#define R_CEVR              0x154
#define R_EVR               0x158
#define R_RIBIDATA          0x15c
#define R_SER               0x160
#define R_RMR               0x164
#define R_SCONFIG2          0x16c

/* CFGR */
#define CFGR_MASTER_EN      (1u << 0)
#define CFGR_SMODE          (1u << 18)
#define CFGR_TSFSET         (1u << 30)

/* EVR / IER / CEVR */
#define EVR_CFEF            (1u << 0)
#define EVR_TXFEF           (1u << 1)
#define EVR_CFNFF           (1u << 2)
#define EVR_SFNEF           (1u << 3)
#define EVR_TXFNFF          (1u << 4)
#define EVR_RXFNEF          (1u << 5)
#define EVR_RXEF            (1u << 8)
#define EVR_FCF             (1u << 9)
#define EVR_ERRF            (1u << 11)
#define EVR_IBIF            (1u << 15)

/* SER */
#define SER_ANACK           (1u << 8)

/* SR */
#define SR_MID_SHIFT        24
#define SR_DIR              (1u << 18)
#define SR_XDCNT_MASK       0xffff

/* CR */
#define CR_MEND             (1u << 31)
#define CR_MTYPE_PRIVATE    (2u << 27)
#define CR_MTYPE_DIRECT     (3u << 27)
#define CR_MTYPE_LEGACY_I2C (4u << 27)
#define CR_MTYPE_CCC        (6u << 27)
#define CR_RNW              (1u << 16)

#define SSTATUS_STOP        (1u << 10)
#define SSTATUS_TXNOTFULL   (1u << 12)

#define SINTSET_SLVRST      (1u << 19)

#define TARGET_ADDR         0x32

#define MOCK_TARGET \
    "-device mock-i3c-target,bus=linkedsemi-i3c.0," \
    "static-address=0x32,bcr=0x06,dcr=0x63,pid=0xffeeddccbbaa"

static QTestState *i3c_qtest_init(const char *extra)
{
    return qtest_initf("-M linkedsemi_c -m 256M -display none -serial none "
                       MOCK_TARGET " %s", extra ?: "");
}

static uint32_t i3c_readl(QTestState *qts, uint32_t off)
{
    return qtest_readl(qts, I3C_BASE + off);
}

static void i3c_writel(QTestState *qts, uint32_t off, uint32_t val)
{
    qtest_writel(qts, I3C_BASE + off, val);
}

static bool plic_irq_pending(QTestState *qts, int irq)
{
    uint32_t pending = qtest_readl(qts, PLIC_PENDING_BASE + (irq / 32) * 4);

    return !!(pending & (1u << (irq % 32)));
}

static uint32_t cr_private(uint8_t addr, uint16_t len, bool rnw, bool mend)
{
    return CR_MTYPE_PRIVATE | ((uint32_t)addr << 17) | len |
           (rnw ? CR_RNW : 0) | (mend ? CR_MEND : 0);
}

static uint32_t cr_legacy_i2c(uint8_t addr, uint16_t len, bool rnw)
{
    return CR_MTYPE_LEGACY_I2C | ((uint32_t)addr << 17) | len |
           (rnw ? CR_RNW : 0) | CR_MEND;
}

static void enable_master(QTestState *qts)
{
    i3c_writel(qts, R_CFGR, CFGR_MASTER_EN);
}

static void clear_fcf(QTestState *qts)
{
    i3c_writel(qts, R_CEVR, EVR_FCF);
}

static void test_reset_values(void)
{
    QTestState *qts = i3c_qtest_init(NULL);

    g_assert_cmphex(i3c_readl(qts, R_CFGR), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SCONFIG), ==, 0x002f0000);
    g_assert_cmphex(i3c_readl(qts, R_SDMACTRL), ==, 0x10);
    g_assert_cmphex(i3c_readl(qts, R_SDATACTRL), ==, 0x80000030);
    g_assert_cmphex(i3c_readl(qts, R_TIMINGR0), ==, 0x04080101);
    g_assert_cmphex(i3c_readl(qts, R_TIMINGR1), ==, 0x000f0020);
    g_assert_cmphex(i3c_readl(qts, R_TIMINGR2), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_CCCMASK), ==, 0x7f);
    g_assert_cmphex(i3c_readl(qts, R_ERRWARNMASK), ==, 0x0f3f);
    g_assert_cmphex(i3c_readl(qts, R_EVR), ==,
                    EVR_CFEF | EVR_TXFEF | EVR_TXFNFF | EVR_RXEF);
    g_assert_cmphex(i3c_readl(qts, R_SR), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);

    /* Target-only registers are not modelled. */
    g_assert_cmphex(i3c_readl(qts, R_SSTATUS), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SINTSET), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_DYNADDR), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_PARTNO), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SCONFIG2), ==, 0);

    qtest_quit(qts);
}

static void test_register_semantics(void)
{
    QTestState *qts = i3c_qtest_init(NULL);

    /* CFGR is replaced on write. */
    i3c_writel(qts, R_CFGR, CFGR_MASTER_EN | CFGR_SMODE);
    g_assert_cmphex(i3c_readl(qts, R_CFGR), ==,
                    CFGR_MASTER_EN | CFGR_SMODE);

    /* Plain RW registers. */
    i3c_writel(qts, R_TIMINGR0, 0x12345678);
    g_assert_cmphex(i3c_readl(qts, R_TIMINGR0), ==, 0x12345678);
    i3c_writel(qts, R_CCCMASK, 0x55);
    g_assert_cmphex(i3c_readl(qts, R_CCCMASK), ==, 0x55);
    i3c_writel(qts, R_ERRWARNMASK, 0x0f3f);
    g_assert_cmphex(i3c_readl(qts, R_ERRWARNMASK), ==, 0x0f3f);

    /* DEVRx.DIS is read-only. */
    i3c_writel(qts, R_DEVR1, 0xffffffff);
    g_assert_cmphex(i3c_readl(qts, R_DEVR1), ==, 0x7fffffff);

    /* IER is RW, CEVR is RAZ, EVR/SER are read-only. */
    i3c_writel(qts, R_IER, EVR_FCF);
    g_assert_cmphex(i3c_readl(qts, R_IER), ==, EVR_FCF);
    g_assert_cmphex(i3c_readl(qts, R_CEVR), ==, 0);
    i3c_writel(qts, R_EVR, 0xffffffff);
    g_assert_cmphex(i3c_readl(qts, R_EVR), ==,
                    EVR_CFEF | EVR_TXFEF | EVR_TXFNFF | EVR_RXEF);
    i3c_writel(qts, R_SER, 0xffffffff);
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);

    /* CR/TDR are write-only. */
    g_assert_cmphex(i3c_readl(qts, R_CR), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_TDR), ==, 0);

    /* SDATACTRL triggers only change with UNLOCK; flush bits self-clear. */
    i3c_writel(qts, R_SDATACTRL, (1u << 3) | (1u << 4) | (2u << 6));
    g_assert_cmphex(i3c_readl(qts, R_SDATACTRL) & 0xf0, ==, 0x90);
    i3c_writel(qts, R_SDATACTRL, (1u << 0) | (1u << 1));
    g_assert_cmphex(i3c_readl(qts, R_SDATACTRL) & 0x3, ==, 0);

    /* TSFSET is a self-clearing trigger. */
    i3c_writel(qts, R_CFGR, CFGR_TSFSET);
    g_assert_cmphex(i3c_readl(qts, R_CFGR), ==, 0);

    qtest_quit(qts);
}

static void test_target_registers_unimplemented(void)
{
    QTestState *qts = i3c_qtest_init(NULL);

    /* Target-only registers ignore writes and read as zero. */
    i3c_writel(qts, R_SSTATUS, 0xffffffff);
    i3c_writel(qts, R_SINTSET, 0xffffffff);
    i3c_writel(qts, R_SINTCLR, 0xffffffff);
    i3c_writel(qts, R_SERRWARN, 0xffffffff);
    i3c_writel(qts, R_PARTNO, 0xdeadbeef);
    i3c_writel(qts, R_IDEXT, 0xffffffff);
    i3c_writel(qts, R_MAXLIMITS, 0xffffffff);
    i3c_writel(qts, R_DYNADDR, 0xffffffff);
    i3c_writel(qts, R_SCONFIG2, 0xffffffff);

    g_assert_cmphex(i3c_readl(qts, R_SSTATUS), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SINTSET), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SINTCLR), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SERRWARN), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_PARTNO), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_IDEXT), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_MAXLIMITS), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_DYNADDR), ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_SCONFIG2), ==, 0);

    /* SCONFIG is kept for the driver's init sequence and role notice. */
    i3c_writel(qts, R_SCONFIG, 1);
    g_assert_cmphex(i3c_readl(qts, R_SCONFIG) & 1, ==, 1);

    qtest_quit(qts);
}

static void test_private_transfer(void)
{
    QTestState *qts = i3c_qtest_init(NULL);
    uint32_t evr, sr;

    enable_master(qts);

    /* Controller -> target: "ABCD". */
    i3c_writel(qts, R_CR, cr_private(TARGET_ADDR, 4, false, true));
    i3c_writel(qts, R_TDR, 'A');
    i3c_writel(qts, R_TDR, 'B');
    i3c_writel(qts, R_TDR, 'C');
    i3c_writel(qts, R_TDR, 'D');

    evr = i3c_readl(qts, R_EVR);
    g_assert_cmphex(evr & EVR_FCF, ==, EVR_FCF);
    g_assert_cmphex(evr & EVR_ERRF, ==, 0);
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 4);
    g_assert_cmphex(sr & SR_DIR, ==, 0);
    g_assert_cmphex(sr >> SR_MID_SHIFT, ==, 0); /* first message of the frame */
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);
    clear_fcf(qts);

    /* Target -> controller: read the four bytes back. */
    i3c_writel(qts, R_CR, cr_private(TARGET_ADDR, 4, true, true));
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 'A');
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 'B');
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 'C');
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 'D');

    evr = i3c_readl(qts, R_EVR);
    g_assert_cmphex(evr & EVR_FCF, ==, EVR_FCF);
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 4);
    g_assert_cmphex(sr & SR_DIR, ==, SR_DIR);
    g_assert_cmphex(sr >> SR_MID_SHIFT, ==, 0); /* new frame, MID restarts */
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);

    qtest_quit(qts);
}

static void test_ccc_getpid(void)
{
    QTestState *qts = i3c_qtest_init(NULL);
    uint32_t sr;

    enable_master(qts);

    /* Broadcast GETPID CCC without STOP, then the direct read message. */
    i3c_writel(qts, R_CR, CR_MTYPE_CCC | (0x8d << 16));
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 0);
    g_assert_cmphex(sr >> SR_MID_SHIFT, ==, 0);

    i3c_writel(qts, R_CR, CR_MTYPE_DIRECT | ((uint32_t)TARGET_ADDR << 17) |
                         CR_RNW | 6 | CR_MEND);

    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xaa);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xbb);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xcc);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xdd);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xee);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);

    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 6);
    g_assert_cmphex(sr & SR_DIR, ==, SR_DIR);
    /* Second message of the frame. */
    g_assert_cmphex(sr >> SR_MID_SHIFT, ==, 1);
    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_FCF, ==, EVR_FCF);
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);

    qtest_quit(qts);
}

static void test_entdaa(void)
{
    QTestState *qts = i3c_qtest_init(NULL);
    uint32_t sr;

    enable_master(qts);

    /* Broadcast ENTDAA, STOP on completion. */
    i3c_writel(qts, R_CR, CR_MTYPE_CCC | (0x07 << 16) | CR_MEND);

    /* PID (LSB first), BCR, DCR. */
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xaa);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xbb);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xcc);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xdd);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xee);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x06);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x63);

    /* The hardware sends DA << 1 on the wire. */
    i3c_writel(qts, R_TDR, TARGET_ADDR << 1);

    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_FCF, ==, EVR_FCF);
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 1); /* one target detected */
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);
    clear_fcf(qts);

    /* A private transfer to the newly assigned address must now work. */
    i3c_writel(qts, R_CR, cr_private(TARGET_ADDR, 1, false, true));
    i3c_writel(qts, R_TDR, 0x5a);
    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_FCF, ==, EVR_FCF);
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);

    qtest_quit(qts);
}

static void test_entdaa_two_targets(void)
{
    QTestState *qts = i3c_qtest_init(
        "-device mock-i3c-target,bus=linkedsemi-i3c.0,"
        "static-address=0x33,bcr=0x06,dcr=0x63,pid=0x112233445566");
    uint32_t sr;

    enable_master(qts);

    /* Broadcast ENTDAA, STOP on completion. */
    i3c_writel(qts, R_CR, CR_MTYPE_CCC | (0x07 << 16) | CR_MEND);

    /* First target: static 0x32, PID 0xffeeddccbbaa. */
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xaa);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xbb);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xcc);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xdd);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xee);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x06);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x63);
    i3c_writel(qts, R_TDR, 0x0a << 1);

    /* Second target: static 0x33, PID 0x112233445566. */
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x66);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x55);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x44);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x33);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x22);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x11);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x06);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x63);
    i3c_writel(qts, R_TDR, 0x0b << 1);

    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_FCF, ==, EVR_FCF);
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 2); /* two targets detected */
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);
    clear_fcf(qts);

    /* Each target is reachable at its assigned dynamic address. */
    i3c_writel(qts, R_CR, cr_private(0x0a, 1, false, true));
    i3c_writel(qts, R_TDR, 0x5a);
    i3c_writel(qts, R_CR, cr_private(0x0b, 1, false, true));
    i3c_writel(qts, R_TDR, 0xa5);

    i3c_writel(qts, R_CR, cr_private(0x0a, 1, true, true));
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x5a);
    i3c_writel(qts, R_CR, cr_private(0x0b, 1, true, true));
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xa5);

    qtest_quit(qts);
}

static void test_irq(void)
{
    QTestState *qts = i3c_qtest_init(NULL);

    g_assert_false(plic_irq_pending(qts, I3C_PLIC_IRQ));
    i3c_writel(qts, R_IER, EVR_FCF);

    enable_master(qts);
    i3c_writel(qts, R_CR, cr_private(TARGET_ADDR, 1, false, true));
    i3c_writel(qts, R_TDR, 0x42);

    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_FCF, ==, EVR_FCF);
    g_assert_true(plic_irq_pending(qts, I3C_PLIC_IRQ));

    clear_fcf(qts);
    g_assert_false(plic_irq_pending(qts, I3C_PLIC_IRQ));

    qtest_quit(qts);
}

static void test_i2c_legacy(void)
{
    QTestState *qts = i3c_qtest_init(
        "-device i2c-ddc,bus=linkedsemi-i3c.0-legacy-i2c,address=0x50");
    uint32_t sr;

    enable_master(qts);
    i3c_writel(qts, R_CR, cr_legacy_i2c(0x50, 8, true));

    /* i2c-ddc returns the EDID header. */
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x00);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0xff);
    g_assert_cmphex(i3c_readl(qts, R_RDR), ==, 0x00);

    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 8);
    g_assert_cmphex(sr & SR_DIR, ==, SR_DIR);
    g_assert_cmphex(i3c_readl(qts, R_SER), ==, 0);

    qtest_quit(qts);
}

static void test_address_nack(void)
{
    QTestState *qts = i3c_qtest_init(NULL);

    enable_master(qts);
    i3c_writel(qts, R_CR, cr_private(0x33, 1, false, true));

    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_ERRF, ==, EVR_ERRF);
    g_assert_cmphex(i3c_readl(qts, R_SER) & SER_ANACK, ==, SER_ANACK);

    /* CEVR clears the latched error flag. */
    i3c_writel(qts, R_CEVR, EVR_ERRF);
    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_ERRF, ==, 0);

    qtest_quit(qts);
}

static void test_smode_status_fifo(void)
{
    QTestState *qts = i3c_qtest_init(NULL);
    uint32_t sr;

    /* SMODE=1 enables the S-FIFO and SFNEF. */
    i3c_writel(qts, R_CFGR, CFGR_MASTER_EN | CFGR_SMODE);
    i3c_writel(qts, R_CR, cr_private(TARGET_ADDR, 4, false, true));
    i3c_writel(qts, R_TDR, 'A');
    i3c_writel(qts, R_TDR, 'B');
    i3c_writel(qts, R_TDR, 'C');
    i3c_writel(qts, R_TDR, 'D');

    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_SFNEF, ==, EVR_SFNEF);
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 4);
    g_assert_cmphex(sr & SR_DIR, ==, 0);
    g_assert_cmphex(sr >> SR_MID_SHIFT, ==, 0);
    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_SFNEF, ==, 0);

    /* CCC control words produce status words too, one per message. */
    i3c_writel(qts, R_CR, CR_MTYPE_CCC | (0x8d << 16));
    i3c_writel(qts, R_CR, CR_MTYPE_DIRECT | ((uint32_t)TARGET_ADDR << 17) |
                         CR_RNW | 6 | CR_MEND);
    for (int i = 0; i < 6; i++) {
        (void)i3c_readl(qts, R_RDR);
    }

    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_SFNEF, ==, EVR_SFNEF);
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 0); /* CCC has no data bytes */
    g_assert_cmphex(sr >> SR_MID_SHIFT, ==, 0);
    sr = i3c_readl(qts, R_SR);
    g_assert_cmphex(sr & SR_XDCNT_MASK, ==, 6);
    g_assert_cmphex(sr >> SR_MID_SHIFT, ==, 1);
    g_assert_cmphex(i3c_readl(qts, R_EVR) & EVR_SFNEF, ==, 0);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv64/linkedsemi-i3c/reset", test_reset_values);
    qtest_add_func("/riscv64/linkedsemi-i3c/register-semantics",
                   test_register_semantics);
    qtest_add_func("/riscv64/linkedsemi-i3c/target-registers-unimplemented",
                   test_target_registers_unimplemented);
    qtest_add_func("/riscv64/linkedsemi-i3c/private-transfer",
                   test_private_transfer);
    qtest_add_func("/riscv64/linkedsemi-i3c/ccc-getpid", test_ccc_getpid);
    qtest_add_func("/riscv64/linkedsemi-i3c/entdaa", test_entdaa);
    qtest_add_func("/riscv64/linkedsemi-i3c/entdaa-two-targets",
                   test_entdaa_two_targets);
    qtest_add_func("/riscv64/linkedsemi-i3c/irq", test_irq);
    qtest_add_func("/riscv64/linkedsemi-i3c/i2c-legacy", test_i2c_legacy);
    qtest_add_func("/riscv64/linkedsemi-i3c/address-nack", test_address_nack);
    qtest_add_func("/riscv64/linkedsemi-i3c/smode-status-fifo",
                   test_smode_status_fifo);

    return g_test_run();
}

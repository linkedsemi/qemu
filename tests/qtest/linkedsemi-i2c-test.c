/*
 * QTests for the Linkedsemi I2C controller.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General
 * Public License for more details.
 */

#include "qemu/osdep.h"
#include "libqtest.h"
#include "qapi/qmp/qlist.h"

/*
 * The controller lives on the linkedsemi_c machine.  These addresses mirror
 * hw/riscv/linkedsemi_c.c and include/hw/i2c/linkedsemi_i2c.h.
 */
#define I2C_BASE            0x0000000096002000ULL

#define R_CR1               0x00
#define R_CR2               0x04
#define R_OAR1              0x08
#define R_OAR2              0x0C
#define R_TIMINGR           0x10
#define R_TIMEOUTR          0x14
#define R_SR                0x18
#define R_CFR               0x1C
#define R_PECR              0x20
#define R_RXDR              0x24
#define R_TXDR              0x28
#define R_IER               0x2C
#define R_IDR               0x30
#define R_IVS               0x34
#define R_RIF               0x38
#define R_IFM               0x3C
#define R_ICR               0x40
#define R_STAT              0x44

/* CR1 */
#define CR1_PE              (1u << 0)
#define CR1_SBC             (1u << 16)
#define CR1_NOSTRETCH       (1u << 17)
#define CR1_GCEN            (1u << 19)
#define CR1_PECEN           (1u << 23)

/* CR2 */
#define CR2_SADD_MASK       0x3FFu
#define CR2_RD_WRN          (1u << 10)
#define CR2_ADD10           (1u << 11)
#define CR2_HEAD10R         (1u << 12)
#define CR2_START           (1u << 13)
#define CR2_STOP            (1u << 14)
#define CR2_NACK            (1u << 15)
#define CR2_NBYTES_SHIFT    16
#define CR2_RELOAD          (1u << 24)
#define CR2_AUTOEND         (1u << 25)
#define CR2_PECBYTE         (1u << 26)
#define CR2_QUICK_RD        (3u << 28)

/* OAR1/OAR2 */
#define OAR1_OA1EN          (1u << 15)
#define OAR1_OA1MODE        (1u << 10)
#define OAR2_OA2EN          (1u << 15)

/* SR */
#define SR_TXE              (1u << 0)
#define SR_RXNE             (1u << 2)
#define SR_ADDR             (1u << 3)
#define SR_NACKF            (1u << 4)
#define SR_STOPF            (1u << 5)
#define SR_TC               (1u << 6)
#define SR_TCR              (1u << 7)
#define SR_BERR             (1u << 8)
#define SR_ARLO             (1u << 9)
#define SR_OVR              (1u << 10)
#define SR_PECERR           (1u << 11)
#define SR_TIMEOUT          (1u << 12)
#define SR_ALERT            (1u << 13)
#define SR_BUSY             (1u << 15)
#define SR_DIR              (1u << 16)
#define SR_ADDCODE_SHIFT    17
#define SR_ADDCODE_MASK     (0x7Fu << SR_ADDCODE_SHIFT)
#define SR_TXFLV_SHIFT      24
#define SR_RXFLV_SHIFT      28
#define SR_TXFLV_MASK       (0xFu << SR_TXFLV_SHIFT)
#define SR_RXFLV_MASK       (0xFu << SR_RXFLV_SHIFT)
#define SR_ERR_MASK         (SR_BERR | SR_ARLO | SR_OVR | SR_PECERR | \
                             SR_TIMEOUT | SR_ALERT)

/* CFR */
#define CFR_ADDRCF          (1u << 3)
#define CFR_NACKCF          (1u << 4)
#define CFR_STOPCF          (1u << 5)
#define CFR_ALL             0x3F38u

/* IER/IDR/IVS/RIF/IFM/ICR */
#define IRQ_TXE             (1u << 0)
#define IRQ_RXNE            (1u << 2)
#define IRQ_ADDR            (1u << 3)
#define IRQ_NACK            (1u << 4)
#define IRQ_STOP            (1u << 5)
#define IRQ_TC              (1u << 6)
#define IRQ_TCR             (1u << 7)

/* STAT */
#define STAT_FSM_MASK       0xFu
#define STAT_SCL_OE         (1u << 6)
#define STAT_SDA_OE         (1u << 5)

/*
 * External target attached to the controller bus by i2c_qtest_init().
 * The controller is the only master on the bus.  0x50 carries a 24c256
 * EEPROM attached with -device, like any other board I2C device.
 */
#define TARGET_ADDR         0x51
/* Address programmed in OAR1/OAR2 when the target logic is exercised. */
#define SELF_ADDR           0x2A
#define ABSENT_ADDR         0x33

/*
 * i2c-ddc returns a fixed EDID blob.  Every test starts from a fresh VM, so
 * its register pointer is 0 and the first bytes are the EDID header followed
 * by the generator defaults (vendor "RHT", product 0x1234, serial 0).
 */
static const uint8_t edid_head[] = {
    0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00,
    0x49, 0x14, 0x34, 0x12, 0x00, 0x00, 0x00, 0x00,
    0x2a, 0x18, 0x01, 0x04, 0xa5,
};

static QTestState *i2c_qtest_init(void)
{
    /*
     * The machine now creates all sixteen I2C controllers, so the old
     * "/linkedsemi-i2c/i2c.0" shorthand is ambiguous (it matches by driver
     * type).  Address the bus by its unique name instead: qbus_find_recursive
     * matches "i2c.0" directly.  The DDC must sit on i2c0 at 0x96002000.
     * Address 0x50 carries a user-supplied 24c256 EEPROM.
     */
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none "
                      "-device at24c-eeprom,address=0x50,bus=i2c.0,"
                      "rom-size=32768 "
                      "-device i2c-ddc,address=0x51,bus=i2c.0");
}

/*
 * The machine creates the controllers with linkedsemi_i2c_create(), so the
 * devices have no named QOM path: qdev parks them under /machine/unattached.
 * With sixteen controllers of the same type we cannot pick the first match;
 * identify the one this test drives by its device-id property (i2c0 == 0).
 */
static char *i2c_controller_path(QTestState *qts)
{
    QDict *resp = qtest_qmp(qts, "{ 'execute': 'qom-list',"
                                 "  'arguments': { 'path': '/machine/unattached' } }");
    QList *list = qobject_to(QList, qdict_get(resp, "return"));
    QListEntry *entry;
    char *path = NULL;

    g_assert_nonnull(list);
    QLIST_FOREACH_ENTRY(list, entry) {
        QDict *child = qobject_to(QDict, qlist_entry_obj(entry));
        g_autofree char *cand = NULL;
        QDict *get;

        if (strcmp(qdict_get_str(child, "type"), "child<linkedsemi-i2c>")) {
            continue;
        }
        cand = g_strdup_printf("/machine/unattached/%s",
                               qdict_get_str(child, "name"));
        get = qtest_qmp(qts, "{ 'execute': 'qom-get',"
                             "  'arguments': { 'path': %s,"
                             "                 'property': 'device-id' } }",
                        cand);
        if (qdict_get_int(get, "return") == 0) {
            path = g_steal_pointer(&cand);
            qobject_unref(get);
            break;
        }
        qobject_unref(get);
    }
    qobject_unref(resp);
    g_assert_nonnull(path);
    return path;
}

static uint32_t i2c_readl(QTestState *qts, uint32_t off)
{
    return qtest_readl(qts, I2C_BASE + off);
}

static void i2c_writel(QTestState *qts, uint32_t off, uint32_t val)
{
    qtest_writel(qts, I2C_BASE + off, val);
}

static uint16_t i2c_readw(QTestState *qts, uint32_t off)
{
    return qtest_readw(qts, I2C_BASE + off);
}

static void i2c_writew(QTestState *qts, uint32_t off, uint16_t val)
{
    qtest_writew(qts, I2C_BASE + off, val);
}

static void i2c_writeb(QTestState *qts, uint32_t off, uint8_t val)
{
    qtest_writeb(qts, I2C_BASE + off, val);
}

static uint32_t i2c_sr(QTestState *qts)
{
    return i2c_readl(qts, R_SR);
}

static void i2c_clear_flags(QTestState *qts)
{
    i2c_writel(qts, R_CFR, CFR_ALL);
    i2c_writel(qts, R_ICR, 0x3FFD);
}

static uint32_t i2c_sadd(uint8_t addr7)
{
    return ((uint32_t)addr7 << 1) & CR2_SADD_MASK;
}

static void i2c_master_enable(QTestState *qts)
{
    i2c_writel(qts, R_CR1, CR1_PE | CR1_SBC);
}

static void i2c_master_enable_pec(QTestState *qts)
{
    /* PECEN is only writable while PE=0, so set it with PE in one write. */
    i2c_writel(qts, R_CR1, CR1_PE | CR1_SBC | CR1_PECEN);
}

/* SMBus PEC reference: CRC-8, polynomial 0x07, initial value 0. */
static uint8_t i2c_pec_crc8(uint8_t crc, uint8_t data)
{
    int i;

    crc ^= data;
    for (i = 0; i < 8; i++) {
        crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07)
                           : (uint8_t)(crc << 1);
    }
    return crc;
}

static uint8_t i2c_pec_message(uint8_t addr7, bool recv,
                               const uint8_t *data, size_t len)
{
    uint8_t crc = 0;
    size_t i;

    crc = i2c_pec_crc8(crc, (addr7 << 1) | (recv ? 1 : 0));
    for (i = 0; i < len; i++) {
        crc = i2c_pec_crc8(crc, data[i]);
    }
    return crc;
}

static void i2c_preload_tx(QTestState *qts, const uint8_t *data, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        i2c_writel(qts, R_TXDR, data[i]);
    }
}

static void i2c_expect_rx(QTestState *qts, const uint8_t *data, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        g_assert_cmphex(i2c_readl(qts, R_RXDR) & 0xFF, ==, data[i]);
    }
}

/* Drain @len bytes without checking their value. */
static void i2c_discard_rx(QTestState *qts, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        (void)i2c_readl(qts, R_RXDR);
    }
}

static void test_reset_values(void)
{
    QTestState *qts = i2c_qtest_init();

    g_assert_cmphex(i2c_readl(qts, R_CR1), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_CR2), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_OAR1), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_OAR2), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_TIMINGR), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_TIMEOUTR), ==, 0);
    g_assert_cmphex(i2c_sr(qts), ==, SR_TXE);
    g_assert_cmphex(i2c_readl(qts, R_CFR), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_PECR), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_TXDR), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_IER), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_IDR), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_IVS), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_RIF), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_IFM), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_ICR), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_STAT), ==, 0);
    /* Reading RXDR with an empty FIFO returns 0. */
    g_assert_cmphex(i2c_readl(qts, R_RXDR), ==, 0);

    qtest_quit(qts);
}

static void test_cr2_subword_access(void)
{
    QTestState *qts = i2c_qtest_init();

    /* CR2_0_1 (16-bit): SADD/RD_WRN/ADD10/HEAD10R. */
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR));
    g_assert_cmphex(i2c_readw(qts, R_CR2), ==, i2c_sadd(TARGET_ADDR));

    /* CR2_2 (8-bit): NBYTES. */
    i2c_writeb(qts, R_CR2 + 2, 5);
    g_assert_cmphex(i2c_readl(qts, R_CR2), ==,
                    i2c_sadd(TARGET_ADDR) | (5u << CR2_NBYTES_SHIFT));

    /* CR2_3 (8-bit): RELOAD/AUTOEND. */
    i2c_writeb(qts, R_CR2 + 3, 0x03);
    g_assert_cmphex(i2c_readl(qts, R_CR2), ==,
                    i2c_sadd(TARGET_ADDR) | (5u << CR2_NBYTES_SHIFT) |
                    CR2_RELOAD | CR2_AUTOEND);

    /* A 16-bit CR2_0_1 write must not disturb NBYTES/RELOAD/AUTOEND. */
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_RD_WRN);
    g_assert_cmphex(i2c_readl(qts, R_CR2), ==,
                    i2c_sadd(TARGET_ADDR) | CR2_RD_WRN |
                    (5u << CR2_NBYTES_SHIFT) | CR2_RELOAD | CR2_AUTOEND);

    /* A 32-bit write updates all fields at once. */
    i2c_writel(qts, R_CR2, i2c_sadd(TARGET_ADDR) | (0x42u << 16) |
                             CR2_AUTOEND);
    g_assert_cmphex(i2c_readl(qts, R_CR2), ==,
                    i2c_sadd(TARGET_ADDR) | (0x42u << 16) | CR2_AUTOEND);

    qtest_quit(qts);
}

static void test_pe_reenable_keeps_oar(void)
{
    QTestState *qts = i2c_qtest_init();
    uint32_t oar1 = OAR1_OA1EN | i2c_sadd(SELF_ADDR);
    uint32_t oar2 = OAR2_OA2EN | i2c_sadd(0x68);
    int i;

    i2c_writel(qts, R_OAR1, oar1);
    i2c_writel(qts, R_OAR2, oar2);
    g_assert_cmphex(i2c_readl(qts, R_OAR1), ==, oar1);
    g_assert_cmphex(i2c_readl(qts, R_OAR2), ==, oar2);

    i2c_writel(qts, R_CR1, CR1_PE | CR1_SBC);

    for (i = 0; i < 10; i++) {
        uint32_t cr1 = i2c_readl(qts, R_CR1);

        i2c_writel(qts, R_CR1, cr1 & ~CR1_PE);
        g_assert_cmphex(i2c_readl(qts, R_OAR1), ==, oar1);
        g_assert_cmphex(i2c_readl(qts, R_OAR2), ==, oar2);
        g_assert_cmphex(i2c_sr(qts) & SR_TXE, ==, SR_TXE);
        g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, 0);

        i2c_writel(qts, R_CR1, cr1 | CR1_PE);
        g_assert_cmphex(i2c_sr(qts) & SR_TXE, ==, SR_TXE);
    }

    g_assert_cmphex(i2c_readl(qts, R_CR1) & (CR1_PE | CR1_SBC), ==,
                    CR1_PE | CR1_SBC);
    g_assert_cmphex(i2c_sr(qts) & SR_ERR_MASK, ==, 0);

    qtest_quit(qts);
}

static void test_irq_enable_and_clear(void)
{
    QTestState *qts = i2c_qtest_init();
    char *dev_path = i2c_controller_path(qts);

    qtest_irq_intercept_out_named(qts, dev_path, "sysbus-irq");
    g_free(dev_path);

    /* PE 0 -> 1 raises RIF.TXE; the IRQ follows IVS. */
    i2c_writel(qts, R_CR1, CR1_PE | CR1_SBC);
    g_assert_cmphex(i2c_readl(qts, R_RIF) & IRQ_TXE, ==, IRQ_TXE);
    g_assert_false(qtest_get_irq(qts, 0));

    i2c_writel(qts, R_IER, IRQ_TXE);
    g_assert_cmphex(i2c_readl(qts, R_IVS) & IRQ_TXE, ==, IRQ_TXE);
    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_TXE, ==, IRQ_TXE);
    g_assert_true(qtest_get_irq(qts, 0));

    i2c_writel(qts, R_ICR, IRQ_TXE);
    g_assert_cmphex(i2c_readl(qts, R_RIF) & IRQ_TXE, ==, 0);
    g_assert_false(qtest_get_irq(qts, 0));

    /* IDR masks the source without clearing RIF. */
    i2c_writel(qts, R_IER, IRQ_TXE);
    i2c_writel(qts, R_SR, SR_TXE);
    i2c_writel(qts, R_IDR, IRQ_TXE);
    g_assert_cmphex(i2c_readl(qts, R_IVS) & IRQ_TXE, ==, 0);
    g_assert_false(qtest_get_irq(qts, 0));

    /*
     * Writes of 0 are no-ops and the later write wins: IER only sets,
     * IDR only clears, so the two registers act on the same latch in
     * program order.
     */
    i2c_writel(qts, R_IER, 0);
    g_assert_cmphex(i2c_readl(qts, R_IVS) & IRQ_TXE, ==, 0);
    i2c_writel(qts, R_IDR, IRQ_TXE);
    i2c_writel(qts, R_IER, IRQ_TXE);
    g_assert_cmphex(i2c_readl(qts, R_IVS) & IRQ_TXE, ==, IRQ_TXE);
    i2c_writel(qts, R_IER, IRQ_TXE);
    i2c_writel(qts, R_IDR, IRQ_TXE);
    g_assert_cmphex(i2c_readl(qts, R_IVS) & IRQ_TXE, ==, 0);
    g_assert_false(qtest_get_irq(qts, 0));

    qtest_quit(qts);
}

/*
 * Master transmit to the external i2c-ddc target.  The target acknowledges
 * every byte, so the whole window completes and TC is raised.  On hardware
 * the master address phase does not raise SR.ADDR (that flag is the target
 * address-match event), and a byte never comes back through RXDR.
 */
static void test_master_tx(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t data[] = { 0x11, 0x22, 0x33, 0x44 };
    uint32_t sr;

    i2c_master_enable(qts);
    i2c_preload_tx(qts, data, sizeof(data));

    i2c_writeb(qts, R_CR2 + 2, sizeof(data));
    i2c_writeb(qts, R_CR2 + 3, 0);    /* RELOAD=0, AUTOEND=0 */
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_TCR, ==, 0);
    g_assert_cmphex(sr & SR_NACKF, ==, 0);
    g_assert_cmphex(sr & SR_ADDR, ==, 0);
    g_assert_cmphex(sr & SR_BUSY, ==, SR_BUSY);
    g_assert_cmphex(sr & SR_ERR_MASK, ==, 0);
    g_assert_cmphex(sr & SR_DIR, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);
    g_assert_cmphex((sr & SR_RXFLV_MASK) >> SR_RXFLV_SHIFT, ==, 0);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_STOP);
    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);
    /* Idle again: FSM code 0 and both outputs released. */
    g_assert_cmphex(i2c_readl(qts, R_STAT), ==, 0);

    qtest_quit(qts);
}

/* Master receive: i2c-ddc serves the start of its EDID blob. */
static void test_master_rx(void)
{
    QTestState *qts = i2c_qtest_init();
    uint32_t sr;

    i2c_master_enable(qts);

    i2c_writeb(qts, R_CR2 + 2, 4);
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_TCR, ==, 0);
    g_assert_cmphex(sr & SR_ADDR, ==, 0);
    g_assert_cmphex(sr & SR_RXNE, ==, SR_RXNE);
    g_assert_cmphex(sr & SR_BUSY, ==, SR_BUSY);
    g_assert_cmphex(sr & SR_DIR, ==, SR_DIR);
    g_assert_cmphex(sr & SR_ERR_MASK, ==, 0);
    g_assert_cmphex((sr & SR_RXFLV_MASK) >> SR_RXFLV_SHIFT, ==, 4);

    i2c_expect_rx(qts, edid_head, 4);

    i2c_writew(qts, R_CR2,
               i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, 0);

    qtest_quit(qts);
}

/*
 * Write @total bytes through RELOAD windows of 8 bytes.  This mirrors the
 * driver, which programs RELOAD before NBYTES and leaves RELOAD set for
 * every window except the last one.
 */
static void test_reload_write_windows(void)
{
    QTestState *qts = i2c_qtest_init();
    enum { WINDOW = 8, TOTAL = 24 };
    uint8_t data[WINDOW];
    unsigned sent = 0;
    unsigned w;

    i2c_master_enable(qts);

    for (w = 0; w < TOTAL / WINDOW; w++) {
        bool last = (w == TOTAL / WINDOW - 1);
        unsigned i;

        for (i = 0; i < WINDOW; i++) {
            data[i] = sent + i;
        }

        i2c_writeb(qts, R_CR2 + 3, last ? 0 : 0x01);
        i2c_writeb(qts, R_CR2 + 2, WINDOW);

        if (w == 0) {
            i2c_preload_tx(qts, data, WINDOW);
            i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);
        } else {
            i2c_preload_tx(qts, data, WINDOW);
        }

        g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, SR_BUSY);
        if (last) {
            g_assert_cmphex(i2c_sr(qts) & SR_TC, ==, SR_TC);
            g_assert_cmphex(i2c_sr(qts) & SR_TCR, ==, 0);
        } else {
            g_assert_cmphex(i2c_sr(qts) & SR_TCR, ==, SR_TCR);
            g_assert_cmphex(i2c_sr(qts) & SR_TC, ==, 0);
        }

        /* The external target acknowledged every byte of the window. */
        g_assert_cmphex((i2c_sr(qts) & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT,
                        ==, 0);
        sent += WINDOW;
    }

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);

    qtest_quit(qts);
}

/* Read 16 bytes from i2c-ddc through two RELOAD windows. */
static void test_reload_read_windows(void)
{
    QTestState *qts = i2c_qtest_init();
    enum { WINDOW = 8, TOTAL = 16 };
    unsigned got = 0;
    unsigned w;

    i2c_master_enable(qts);

    for (w = 0; w < TOTAL / WINDOW; w++) {
        bool last = (w == TOTAL / WINDOW - 1);

        i2c_writeb(qts, R_CR2 + 3, last ? 0 : 0x01);
        i2c_writeb(qts, R_CR2 + 2, WINDOW);
        if (w == 0) {
            i2c_writew(qts, R_CR2,
                       i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_START);
        }

        if (last) {
            g_assert_cmphex(i2c_sr(qts) & SR_TC, ==, SR_TC);
            g_assert_cmphex(i2c_sr(qts) & SR_TCR, ==, 0);
        } else {
            g_assert_cmphex(i2c_sr(qts) & SR_TCR, ==, SR_TCR);
            g_assert_cmphex(i2c_sr(qts) & SR_TC, ==, 0);
        }

        i2c_expect_rx(qts, edid_head + got, WINDOW);
        got += WINDOW;
    }

    i2c_writew(qts, R_CR2,
               i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);

    qtest_quit(qts);
}

static void test_address_nack_auto_stop(void)
{
    QTestState *qts = i2c_qtest_init();
    uint32_t sr;

    i2c_master_enable(qts);
    i2c_writel(qts, R_TXDR, 0x5A);
    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(ABSENT_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_NACKF, ==, SR_NACKF);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);
    g_assert_cmphex(sr & (SR_TC | SR_TCR), ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_CR2) & CR2_START, ==, 0);
    /* The refused byte stays queued, as on hardware. */
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 1);

    /* CFR clears the latched flags. */
    i2c_writel(qts, R_CFR, CFR_NACKCF | CFR_STOPCF);
    g_assert_cmphex(i2c_sr(qts) & (SR_NACKF | SR_STOPF), ==, 0);

    qtest_quit(qts);
}

/*
 * The controller has a single state machine: while it is the master its
 * target address comparator is inactive, so it never acknowledges its own
 * OAR1.  The master sees a NACK in the address phase.
 */
static void test_self_address_nack(void)
{
    QTestState *qts = i2c_qtest_init();
    uint32_t sr;

    i2c_master_enable(qts);
    i2c_writel(qts, R_OAR1, OAR1_OA1EN | i2c_sadd(SELF_ADDR));
    i2c_preload_tx(qts, (const uint8_t[]){ 0x12 }, 1);

    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(SELF_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_NACKF, ==, SR_NACKF);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & SR_ADDR, ==, 0);
    g_assert_cmphex(sr & (SR_TC | SR_TCR), ==, 0);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 1);

    qtest_quit(qts);
}

static void test_quick_command(void)
{
    QTestState *qts = i2c_qtest_init();
    uint32_t sr;

    i2c_master_enable(qts);

    /*
     * Quick read: address, one data byte, then STOP.  QUICK=0b11 selects
     * the read variant and RELOAD must be set because no data window ends
     * this transfer.  i2c-ddc returns the first EDID byte.
     */
    i2c_writel(qts, R_CR2, i2c_sadd(TARGET_ADDR) |
                             (1u << CR2_NBYTES_SHIFT) |
                             CR2_QUICK_RD | CR2_RELOAD |
                             CR2_START | CR2_STOP);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & (SR_TC | SR_TCR), ==, 0);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_RXDR) & 0xFF, ==, edid_head[0]);

    /* Quick write: address + STOP, no data phase. */
    i2c_clear_flags(qts);
    i2c_writel(qts, R_CR2, i2c_sadd(TARGET_ADDR) |
                             (1u << CR2_NBYTES_SHIFT) |
                             CR2_RELOAD | CR2_START | CR2_STOP);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & (SR_TC | SR_TCR), ==, 0);
    g_assert_cmphex(sr & SR_RXNE, ==, 0);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);

    qtest_quit(qts);
}

/*
 * SR.TXE is write-1-to-flush: writing 1 to bit 0 discards the transmit
 * FIFO.  Bit 0 of a higher byte lane (SR.BERR at SR+1) must not flush.
 */
static void test_txe_flush(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t stale[] = { 0xAA, 0xBB, 0xCC };
    const uint8_t data[] = { 0x11, 0x22 };
    uint32_t sr;

    i2c_master_enable(qts);
    i2c_preload_tx(qts, stale, sizeof(stale));
    g_assert_cmphex((i2c_sr(qts) & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==,
                    sizeof(stale));

    /* SR+1 bit 0 is SR.BERR, not TXE: it must not flush the FIFO. */
    i2c_writeb(qts, R_SR + 1, 0x01);
    g_assert_cmphex((i2c_sr(qts) & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==,
                    sizeof(stale));

    /* Writing 1 to SR.TXE flushes the FIFO and reports TXE. */
    i2c_writel(qts, R_SR, SR_TXE);
    sr = i2c_sr(qts);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);
    g_assert_cmphex(sr & SR_TXE, ==, SR_TXE);
    g_assert_cmphex(i2c_readl(qts, R_RIF) & IRQ_TXE, ==, IRQ_TXE);

    /* The flushed bytes must never reach the bus: only the new data does. */
    i2c_preload_tx(qts, data, sizeof(data));
    i2c_writeb(qts, R_CR2 + 2, sizeof(data));
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_NACKF, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);

    qtest_quit(qts);
}

/*
 * A 16-byte master write preloads only 8 bytes, so the master pauses on
 * the empty TX FIFO until software supplies the rest.  Changing OAR1
 * while paused must not disturb the transfer already on the bus.
 */
static void test_pause_and_oar_toggle(void)
{
    QTestState *qts = i2c_qtest_init();
    uint8_t data[16];
    uint32_t sr;
    int i;

    i2c_master_enable(qts);
    i2c_writel(qts, R_OAR1, OAR1_OA1EN | i2c_sadd(SELF_ADDR));
    for (i = 0; i < ARRAY_SIZE(data); i++) {
        data[i] = 0x40 + i;
    }

    i2c_preload_tx(qts, data, 8);
    i2c_writeb(qts, R_CR2 + 2, ARRAY_SIZE(data));
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_BUSY, ==, SR_BUSY);
    g_assert_cmphex(sr & SR_TC, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);

    /*
     * Paused in the data window: STAT reports the register-header FSM code
     * M_DATA (5) and both outputs enabled while this controller drives.
     */
    g_assert_cmphex(i2c_readl(qts, R_STAT) & STAT_FSM_MASK, ==, 5);
    g_assert_cmphex(i2c_readl(qts, R_STAT) & (STAT_SCL_OE | STAT_SDA_OE),
                    ==, STAT_SCL_OE | STAT_SDA_OE);

    i2c_writel(qts, R_OAR1, 0);
    g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, SR_BUSY);
    i2c_writel(qts, R_OAR1, OAR1_OA1EN | i2c_sadd(SELF_ADDR));

    for (i = 8; i < ARRAY_SIZE(data); i++) {
        i2c_writel(qts, R_TXDR, data[i]);
    }

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_BUSY, ==, SR_BUSY);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_STOP);
    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);

    qtest_quit(qts);
}

/*
 * There is no 10-bit target on the bus, and the controller does not answer
 * its own 10-bit address either: both attempts end in an address NACK.
 */
static void test_10bit_address_nack(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint32_t sadd = 0x1E5;
    uint32_t sr;

    i2c_master_enable(qts);
    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, sadd | CR2_ADD10 | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_NACKF, ==, SR_NACKF);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);
    g_assert_cmphex(sr & (SR_TC | SR_TCR), ==, 0);

    /* Same transfer, but the address is now the controller's own OA1. */
    i2c_clear_flags(qts);
    i2c_writel(qts, R_OAR1, OAR1_OA1EN | OAR1_OA1MODE | sadd);
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, sadd | CR2_ADD10 | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_NACKF, ==, SR_NACKF);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);
    g_assert_cmphex(sr & (SR_TC | SR_TCR), ==, 0);

    qtest_quit(qts);
}

/*
 * QT-DRV-07: register write followed by a repeated-START read.  The write
 * sets the i2c-ddc register pointer to 0; the read returns the EDID header.
 */
static void test_repeated_start_read(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t reg = 0x00;
    uint32_t sr;

    i2c_master_enable(qts);

    /* Write phase: one byte, no STOP, AUTOEND=0. */
    i2c_preload_tx(qts, &reg, 1);
    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_BUSY, ==, SR_BUSY);

    /* Read phase: repeated START with RD_WRN, programmed in one 32-bit write. */
    i2c_writel(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_RD_WRN |
                             (8u << CR2_NBYTES_SHIFT) |
                             CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_DIR, ==, SR_DIR);
    g_assert_cmphex((sr & SR_RXFLV_MASK) >> SR_RXFLV_SHIFT, ==, 8);
    i2c_expect_rx(qts, edid_head, 8);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, 0);

    qtest_quit(qts);
}

/*
 * QT-DRV-06: after TC, the driver continues the transfer without START by
 * setting RELOAD, writing NBYTES, and only then clearing RELOAD (the bytes
 * are supplied later from the TXE interrupt).  A NBYTES write with RELOAD=0
 * after TC is instead the prelude to a repeated START and must not open a
 * window on its own.
 */
static void test_continuation_write(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t data[] = { 0x01, 0x02, 0x03 };
    uint32_t sr;

    i2c_master_enable(qts);

    i2c_preload_tx(qts, data, 1);
    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);
    g_assert_cmphex(i2c_sr(qts) & SR_TC, ==, SR_TC);

    /* No START, but RELOAD marks the continuation: NBYTES opens the window. */
    i2c_writeb(qts, R_CR2 + 3, 0x01);
    i2c_writeb(qts, R_CR2 + 2, 2);
    i2c_writeb(qts, R_CR2 + 3, 0x00);

    /* Nothing was preloaded: the master holds the bus until TXDR is fed. */
    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_BUSY, ==, SR_BUSY);
    g_assert_cmphex(sr & SR_TC, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);

    i2c_writel(qts, R_TXDR, data[1]);
    i2c_writel(qts, R_TXDR, data[2]);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);

    qtest_quit(qts);
}

/*
 * SMBus PEC, master transmit: NBYTES includes the PEC byte, which the
 * controller generates and sends after the NBYTES - 1 data bytes.
 */
static void test_pec_master_tx(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t data[] = { 0x11, 0x22, 0x33 };
    uint8_t pec = i2c_pec_message(TARGET_ADDR, false, data, sizeof(data));
    uint32_t sr;

    i2c_master_enable_pec(qts);
    i2c_preload_tx(qts, data, sizeof(data));

    i2c_writeb(qts, R_CR2 + 2, sizeof(data) + 1);
    i2c_writeb(qts, R_CR2 + 3, CR2_PECBYTE >> 24);
    /* PECBYTE is set-only: writing 0 must not cancel the request. */
    i2c_writeb(qts, R_CR2 + 3, 0x00);
    g_assert_cmphex(i2c_readl(qts, R_CR2) & CR2_PECBYTE, ==, CR2_PECBYTE);
    g_assert_cmphex(i2c_readl(qts, R_CR1) & CR1_PECEN, ==, CR1_PECEN);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_TCR, ==, 0);
    g_assert_cmphex(sr & SR_ERR_MASK, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);
    g_assert_cmphex((sr & SR_RXFLV_MASK) >> SR_RXFLV_SHIFT, ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_PECR) & 0xFF, ==, pec);
    g_assert_cmphex(i2c_readl(qts, R_CR2) & CR2_PECBYTE, ==, 0);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);

    qtest_quit(qts);
}

/*
 * SMBus PEC, master receive: i2c-ddc sends the EDID bytes and does not know
 * about PEC, so the byte in the PEC position never matches.  The controller
 * must NACK it, report PECERR and still deliver it through RXDR.
 */
static void test_pec_master_rx_error(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t data[] = { 0x00, 0xFF, 0xFF };   /* EDID[0..2] */
    uint8_t received;
    uint8_t pec = i2c_pec_message(TARGET_ADDR, true, data, sizeof(data));
    uint32_t sr;

    i2c_master_enable_pec(qts);

    i2c_writeb(qts, R_CR2 + 2, sizeof(data) + 1);
    i2c_writeb(qts, R_CR2 + 3, CR2_PECBYTE >> 24);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_PECERR, ==, SR_PECERR);
    g_assert_cmphex(sr & (SR_ERR_MASK & ~SR_PECERR), ==, 0);
    g_assert_cmphex((sr & SR_RXFLV_MASK) >> SR_RXFLV_SHIFT,
                    ==, sizeof(data) + 1);

    i2c_expect_rx(qts, data, sizeof(data));
    received = i2c_readl(qts, R_RXDR) & 0xFF;
    g_assert_cmphex(received, ==, edid_head[sizeof(data)]);
    g_assert_cmphex(received, !=, pec);
    /* PECR reports the CRC computed by hardware, not the received byte. */
    g_assert_cmphex(i2c_readl(qts, R_PECR) & 0xFF, ==, pec);
    g_assert_cmphex(i2c_readl(qts, R_CR2) & CR2_PECBYTE, ==, 0);

    i2c_writew(qts, R_CR2,
               i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);

    qtest_quit(qts);
}

/*
 * Linux's SMBus block-read pattern: the first window reloads and carries
 * no PEC even though PECBYTE is set; the final window (RELOAD=0) carries
 * the PEC byte, and the CRC spans the bytes of all windows.
 */
static void test_pec_reload_window(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t data[] = { 0x10, 0x11, 0x12 };
    uint8_t pec = i2c_pec_message(TARGET_ADDR, false, data, sizeof(data));
    uint32_t sr;

    i2c_master_enable_pec(qts);

    i2c_preload_tx(qts, data, 2);
    i2c_writeb(qts, R_CR2 + 2, 2);
    i2c_writeb(qts, R_CR2 + 3, (CR2_RELOAD | CR2_PECBYTE) >> 24);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TCR, ==, SR_TCR);
    g_assert_cmphex(sr & SR_TC, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);

    /* Final window: NBYTES=2 means one data byte plus the PEC byte. */
    i2c_preload_tx(qts, data + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, CR2_PECBYTE >> 24);   /* RELOAD=0 */
    i2c_writeb(qts, R_CR2 + 2, 2);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_TCR, ==, 0);
    g_assert_cmphex(sr & SR_ERR_MASK, ==, 0);
    g_assert_cmphex((sr & SR_TXFLV_MASK) >> SR_TXFLV_SHIFT, ==, 0);
    g_assert_cmphex(i2c_readl(qts, R_PECR) & 0xFF, ==, pec);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);

    qtest_quit(qts);
}

static void test_autoend(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t data[] = { 0x01, 0x02, 0x03 };
    uint32_t sr;

    i2c_master_enable(qts);
    i2c_preload_tx(qts, data, sizeof(data));
    i2c_writeb(qts, R_CR2 + 2, sizeof(data));
    i2c_writeb(qts, R_CR2 + 3, 0x02);         /* AUTOEND */
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    g_assert_cmphex(sr & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(sr & SR_TCR, ==, 0);
    g_assert_cmphex(sr & SR_BUSY, ==, 0);
    /* AUTOEND clears START/STOP in CR2, as on the hardware. */
    g_assert_cmphex(i2c_readl(qts, R_CR2) & (CR2_START | CR2_STOP), ==, 0);

    qtest_quit(qts);
}

/* Exercise 128 RELOAD windows of 8 bytes (the maximum NBYTES is 255). */
static void large_windowed_transfer(bool recv)
{
    QTestState *qts = i2c_qtest_init();
    enum { WINDOW = 8, TOTAL = 1024 };
    uint8_t data[WINDOW];
    unsigned off;

    i2c_master_enable(qts);

    for (off = 0; off < TOTAL; off += WINDOW) {
        bool last = (off + WINDOW >= TOTAL);
        unsigned i;

        for (i = 0; i < WINDOW; i++) {
            data[i] = (uint8_t)(off + i);
        }

        if (!recv) {
            i2c_preload_tx(qts, data, WINDOW);
        }
        i2c_writeb(qts, R_CR2 + 3, last ? 0 : 0x01);
        i2c_writeb(qts, R_CR2 + 2, WINDOW);
        if (off == 0) {
            i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) |
                       (recv ? CR2_RD_WRN : 0) | CR2_START);
        }

        if (last) {
            g_assert_cmphex(i2c_sr(qts) & SR_TC, ==, SR_TC);
            g_assert_cmphex(i2c_sr(qts) & SR_TCR, ==, 0);
        } else {
            g_assert_cmphex(i2c_sr(qts) & SR_TCR, ==, SR_TCR);
            g_assert_cmphex(i2c_sr(qts) & SR_TC, ==, 0);
        }

        if (recv) {
            if (off == 0) {
                /* The first window is the fixed EDID header. */
                i2c_expect_rx(qts, edid_head, WINDOW);
            } else {
                i2c_discard_rx(qts, WINDOW);
            }
        }
    }

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) |
               (recv ? CR2_RD_WRN : 0) | CR2_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, 0);

    qtest_quit(qts);
}

static void test_large_write(void)
{
    large_windowed_transfer(false);
}

static void test_large_read(void)
{
    large_windowed_transfer(true);
}

/*
 * Replay the reference driver's interrupt-driven master write.  The driver
 * enables TXE and then writes exactly one TXDR byte per TXE interrupt,
 * clearing ICR.TXE first.  The model must re-assert TXE after each byte
 * leaves the FIFO; an edge-only latch would stall after the first byte.
 */
static void test_driver_isr_master_tx(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t data[] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x17, 0x28 };
    unsigned remain = sizeof(data);
    unsigned fed = 0;
    unsigned guard;
    uint32_t ifm;

    /* Driver init: PE=1, SBC=1, clear flags, enable STOP/NACK. */
    i2c_master_enable(qts);
    i2c_writel(qts, R_CFR, CFR_ALL);
    i2c_writel(qts, R_ICR, 0x3FFD);
    i2c_writel(qts, R_IER, IRQ_NACK | IRQ_STOP);

    /* i2c_reenable(dev, true): PE 1->0->1, SBC, NBYTES=1, RELOAD=1. */
    i2c_writel(qts, R_CR1, i2c_readl(qts, R_CR1) & ~CR1_PE);
    i2c_writel(qts, R_CFR, CFR_ALL);
    i2c_writel(qts, R_CR1, i2c_readl(qts, R_CR1) | CR1_SBC | CR1_PE);
    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, 0x01);           /* RELOAD */

    /* config->reg->SR = I2C_SR_TXE_MASK (flush TX FIFO). */
    i2c_writel(qts, R_SR, SR_TXE);

    /* First message: RELOAD=0, NBYTES=len, START. */
    i2c_writeb(qts, R_CR2 + 3, 0x00);
    i2c_writeb(qts, R_CR2 + 2, sizeof(data));
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);
    i2c_writel(qts, R_IER, IRQ_TXE);

    /* TXE ISR, one byte per interrupt. */
    for (guard = 0; guard < 100; guard++) {
        ifm = i2c_readl(qts, R_IFM);
        g_assert_cmphex(ifm & IRQ_TXE, ==, IRQ_TXE);
        i2c_writel(qts, R_ICR, IRQ_TXE);
        i2c_writel(qts, R_TXDR, data[fed]);
        fed++;
        remain--;
        if (!remain) {
            break;
        }
    }
    g_assert_cmpuint(fed, ==, sizeof(data));

    /*
     * The next TXE interrupt sees xfer_remain == 0 and switches to
     * TC/TCR.  TXE must still be pending at this point.
     */
    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_TXE, ==, IRQ_TXE);
    i2c_writel(qts, R_ICR, IRQ_TXE);
    i2c_writel(qts, R_IDR, IRQ_TXE);
    i2c_writel(qts, R_IER, IRQ_TC | IRQ_TCR);

    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_TC, ==, IRQ_TC);
    i2c_writel(qts, R_ICR, IRQ_TC);
    i2c_writel(qts, R_IDR, IRQ_TC | IRQ_TCR);

    g_assert_cmphex(i2c_sr(qts) & SR_ERR_MASK, ==, 0);
    g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, SR_BUSY);

    /* Driver STOP: CR2_0_1 |= STOP, then the STOP ISR. */
    i2c_writew(qts, R_CR2, i2c_readw(qts, R_CR2) | CR2_STOP);
    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_STOP, ==, IRQ_STOP);
    i2c_writel(qts, R_ICR, IRQ_STOP);
    i2c_writel(qts, R_IDR, IRQ_TXE | IRQ_RXNE);

    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, 0);

    qtest_quit(qts);
}

/*
 * Replay the driver's write-then-read sequence.  For the RESTART message
 * the driver writes NBYTES while RELOAD=0 and only then writes START; that
 * NBYTES write must not open a continuation window, or the read data ends
 * up being transmitted as a write before the repeated START.
 */
static void test_driver_isr_write_read(void)
{
    QTestState *qts = i2c_qtest_init();
    const uint8_t reg = 0x00;
    uint8_t got_data[4];
    unsigned got = 0;
    unsigned guard;
    uint32_t ifm;
    uint32_t oar1, oar2;

    i2c_master_enable(qts);
    i2c_writel(qts, R_CFR, CFR_ALL);
    i2c_writel(qts, R_ICR, 0x3FFD);
    i2c_writel(qts, R_IER, IRQ_NACK | IRQ_STOP);

    /* i2c_reenable(dev, true) */
    i2c_writel(qts, R_CR1, i2c_readl(qts, R_CR1) & ~CR1_PE);
    i2c_writel(qts, R_CR1, i2c_readl(qts, R_CR1) | CR1_SBC | CR1_PE);
    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writeb(qts, R_CR2 + 3, 0x01);
    i2c_writel(qts, R_SR, SR_TXE);

    /* Message 1: write one register address byte, no STOP. */
    i2c_writeb(qts, R_CR2 + 3, 0x00);
    i2c_writeb(qts, R_CR2 + 2, 1);
    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_START);
    i2c_writel(qts, R_IER, IRQ_TXE);

    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_TXE, ==, IRQ_TXE);
    i2c_writel(qts, R_ICR, IRQ_TXE);
    i2c_writel(qts, R_TXDR, reg);
    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_TXE, ==, IRQ_TXE);
    i2c_writel(qts, R_ICR, IRQ_TXE);
    i2c_writel(qts, R_IDR, IRQ_TXE);
    i2c_writel(qts, R_IER, IRQ_TC | IRQ_TCR);
    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_TC, ==, IRQ_TC);
    i2c_writel(qts, R_ICR, IRQ_TC);
    i2c_writel(qts, R_IDR, IRQ_TC | IRQ_TCR);

    /* Message 2: RESTART, read four EDID bytes. */
    i2c_writeb(qts, R_CR2 + 3, 0x00);           /* RELOAD=0 before NBYTES */
    i2c_writeb(qts, R_CR2 + 2, sizeof(got_data)); /* must not start a window */

    /*
     * The NBYTES write alone must not open a data window: the bus stays
     * busy and nothing is received before the repeated START.
     */
    g_assert_cmphex((i2c_sr(qts) & SR_RXFLV_MASK) >> SR_RXFLV_SHIFT, ==, 0);
    g_assert_cmphex(i2c_sr(qts) & SR_BUSY, ==, SR_BUSY);

    i2c_writew(qts, R_CR2, i2c_sadd(TARGET_ADDR) | CR2_RD_WRN | CR2_START);

    g_assert_cmphex(i2c_sr(qts) & SR_DIR, ==, SR_DIR);
    g_assert_cmphex(i2c_readl(qts, R_CR2) & CR2_START, ==, 0);

    i2c_writel(qts, R_IER, IRQ_RXNE);

    /* RXNE ISR: OAR toggling, then drain until xfer_remain == 0. */
    for (guard = 0; guard < 100; guard++) {
        ifm = i2c_readl(qts, R_IFM);
        g_assert_cmphex(ifm & IRQ_RXNE, ==, IRQ_RXNE);

        /* i2c_slave_addr_reenable() runs on every RXNE interrupt. */
        oar1 = i2c_readl(qts, R_OAR1);
        oar2 = i2c_readl(qts, R_OAR2);
        i2c_writel(qts, R_OAR1, oar1 & ~OAR1_OA1EN);
        i2c_writel(qts, R_OAR2, oar2 & ~OAR2_OA2EN);
        i2c_writel(qts, R_OAR1, oar1);
        i2c_writel(qts, R_OAR2, oar2);

        while (got < sizeof(got_data)) {
            got_data[got++] = i2c_readl(qts, R_RXDR) & 0xFF;
            if (got == sizeof(got_data)) {
                i2c_writel(qts, R_IDR, IRQ_RXNE);
                i2c_writel(qts, R_IER, IRQ_TC | IRQ_TCR);
                break;
            }
            if (!(i2c_sr(qts) & SR_RXNE)) {
                break;
            }
        }
        i2c_writel(qts, R_ICR, IRQ_RXNE);
        if (got == sizeof(got_data)) {
            break;
        }
    }
    g_assert_cmpuint(got, ==, sizeof(got_data));
    g_assert_cmpmem(got_data, sizeof(got_data), edid_head, sizeof(got_data));

    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_TC, ==, IRQ_TC);
    i2c_writel(qts, R_ICR, IRQ_TC);
    i2c_writel(qts, R_IDR, IRQ_TC | IRQ_TCR);

    /* STOP from the driver. */
    i2c_writew(qts, R_CR2,
               i2c_readw(qts, R_CR2) | CR2_RD_WRN | CR2_STOP);
    g_assert_cmphex(i2c_readl(qts, R_IFM) & IRQ_STOP, ==, IRQ_STOP);
    i2c_writel(qts, R_ICR, IRQ_STOP);
    g_assert_cmphex(i2c_sr(qts) & SR_STOPF, ==, SR_STOPF);
    g_assert_cmphex(i2c_sr(qts) & SR_ERR_MASK, ==, 0);

    qtest_quit(qts);
}

/*
 * A 24c256 EEPROM attached with -device on i2c0 at 0x50 (the way board I2C
 * devices are added).  Point it at word address 0 and read four blank bytes.
 */
static void test_external_eeprom(void)
{
    const uint8_t word_addr[] = { 0x00, 0x00 };
    const uint8_t blank[] = { 0x00, 0x00, 0x00, 0x00 };
    QTestState *qts = i2c_qtest_init();
    uint32_t sr;

    i2c_master_enable(qts);

    /* Set the 16-bit word address. */
    i2c_preload_tx(qts, word_addr, sizeof(word_addr));
    i2c_writeb(qts, R_CR2 + 2, sizeof(word_addr));
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(0x50) | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_NACKF, ==, 0);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    i2c_writew(qts, R_CR2, i2c_sadd(0x50) | CR2_STOP);

    /* A fresh EEPROM reads back as all zeroes. */
    i2c_writeb(qts, R_CR2 + 2, sizeof(blank));
    i2c_writeb(qts, R_CR2 + 3, 0);
    i2c_writew(qts, R_CR2, i2c_sadd(0x50) | CR2_RD_WRN | CR2_START);

    sr = i2c_sr(qts);
    g_assert_cmphex(sr & SR_NACKF, ==, 0);
    g_assert_cmphex(sr & SR_TC, ==, SR_TC);
    i2c_expect_rx(qts, blank, sizeof(blank));
    i2c_writew(qts, R_CR2, i2c_sadd(0x50) | CR2_RD_WRN | CR2_STOP);

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv64/linkedsemi-i2c/reset", test_reset_values);
    qtest_add_func("/riscv64/linkedsemi-i2c/cr2-subword",
                   test_cr2_subword_access);
    qtest_add_func("/riscv64/linkedsemi-i2c/pe-reenable",
                   test_pe_reenable_keeps_oar);
    qtest_add_func("/riscv64/linkedsemi-i2c/irq", test_irq_enable_and_clear);
    qtest_add_func("/riscv64/linkedsemi-i2c/external-eeprom",
                   test_external_eeprom);
    qtest_add_func("/riscv64/linkedsemi-i2c/master-tx", test_master_tx);
    qtest_add_func("/riscv64/linkedsemi-i2c/master-rx", test_master_rx);
    qtest_add_func("/riscv64/linkedsemi-i2c/reload-write",
                   test_reload_write_windows);
    qtest_add_func("/riscv64/linkedsemi-i2c/reload-read",
                   test_reload_read_windows);
    qtest_add_func("/riscv64/linkedsemi-i2c/address-nack",
                   test_address_nack_auto_stop);
    qtest_add_func("/riscv64/linkedsemi-i2c/self-address-nack",
                   test_self_address_nack);
    qtest_add_func("/riscv64/linkedsemi-i2c/quick", test_quick_command);
    qtest_add_func("/riscv64/linkedsemi-i2c/txe-flush", test_txe_flush);
    qtest_add_func("/riscv64/linkedsemi-i2c/pause-toggle",
                   test_pause_and_oar_toggle);
    qtest_add_func("/riscv64/linkedsemi-i2c/10bit-address-nack",
                   test_10bit_address_nack);
    qtest_add_func("/riscv64/linkedsemi-i2c/repeated-start-read",
                   test_repeated_start_read);
    qtest_add_func("/riscv64/linkedsemi-i2c/continuation-write",
                   test_continuation_write);
    qtest_add_func("/riscv64/linkedsemi-i2c/pec-master-tx",
                   test_pec_master_tx);
    qtest_add_func("/riscv64/linkedsemi-i2c/pec-master-rx-error",
                   test_pec_master_rx_error);
    qtest_add_func("/riscv64/linkedsemi-i2c/pec-reload-window",
                   test_pec_reload_window);
    qtest_add_func("/riscv64/linkedsemi-i2c/autoend", test_autoend);
    qtest_add_func("/riscv64/linkedsemi-i2c/large-write",
                   test_large_write);
    qtest_add_func("/riscv64/linkedsemi-i2c/large-read",
                   test_large_read);
    qtest_add_func("/riscv64/linkedsemi-i2c/driver-isr-master-tx",
                   test_driver_isr_master_tx);
    qtest_add_func("/riscv64/linkedsemi-i2c/driver-isr-write-read",
                   test_driver_isr_write_read);

    return g_test_run();
}

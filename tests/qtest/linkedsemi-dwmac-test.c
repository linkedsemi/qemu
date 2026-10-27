/*
 * QTests for the Linkedsemi Synopsys DesignWare MAC (GMAC 5.20).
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
#include "qapi/qmp/qdict.h"
#include "qemu/bitops.h"
#include "qemu/bswap.h"
#include "qemu/cutils.h"
#include "qemu/iov.h"
#include "hw/net/mii.h"
#include "net/eth.h"

/*
 * The device lives on the linkedsemi_c machine; the addresses below mirror
 * hw/riscv/linkedsemi_c.c and hw/net/linkedsemi_dwmac.c.
 */
#define GMAC_BASE               0x0000000095000000ULL
#define PLIC_BASE               0x0000004000000000ULL
#define PLIC_PENDING_BASE       (PLIC_BASE + 0x1000)
#define GMAC_PLIC_IRQ           101

#define DRAM_BASE               0x00000000c0000000ULL
#define DESC_ADDR               (DRAM_BASE + 0x00100000ULL)
#define DATA_ADDR               (DRAM_BASE + 0x00110000ULL)
#define DATA2_ADDR              (DRAM_BASE + 0x00120000ULL)

/* An address outside of any memory region, used to force a DMA fault. */
#define BAD_DMA_ADDR            0x0000000100000000ULL

#define TEST_FRAME_LEN          64
#define TEST_RBSZ               1536
#define TIMEOUT_SECONDS         10

/* Register offsets. */
#define R_MAC_CONFIG            0x0000
#define R_MAC_FRAME_FILTER      0x0008
#define R_MAC_INT_STATUS        0x00b0
#define R_MAC_INT_EN            0x00b4
#define R_GMAC_VERSION          0x0110
#define R_GMAC_HW_FEATURE0      0x011c
#define R_GMAC_HW_FEATURE1      0x0120
#define R_GMAC_HW_FEATURE2      0x0124
#define R_GMAC_HW_FEATURE3      0x0128
#define R_MII_ADDR              0x0200
#define R_MII_DATA              0x0204
#define R_MAC_ADDR0_HIGH        0x0300
#define R_MAC_ADDR0_LOW         0x0304
#define R_MTL_INT_STATUS        0x0c20
#define R_MTL_INT_EN            0x0c24
#define R_DMA_MODE              0x1000
#define R_DMA_CH0_CONTROL       0x1100
#define R_DMA_CH0_TX_CONTROL    0x1104
#define R_DMA_CH0_RX_CONTROL    0x1108
#define R_DMA_CH0_TX_BASE_HI    0x1110
#define R_DMA_CH0_TX_BASE       0x1114
#define R_DMA_CH0_RX_BASE_HI    0x1118
#define R_DMA_CH0_RX_BASE       0x111c
#define R_DMA_CH0_TX_TAIL       0x1120
#define R_DMA_CH0_RX_TAIL       0x1128
#define R_DMA_CH0_TX_RING_LEN   0x112c
#define R_DMA_CH0_RX_RING_LEN   0x1130
#define R_DMA_CH0_INT_EN        0x1134
#define R_DMA_CH0_CUR_TX_DESC   0x1144
#define R_DMA_CH0_CUR_RX_DESC   0x114c
#define R_DMA_CH0_STATUS        0x1160

/* Register bits. */
#define MAC_CONFIG_RE           BIT(0)
#define MAC_CONFIG_TE           BIT(1)
#define MAC_FILTER_PR           BIT(0)

#define MAC_ADDR_HI_AE          BIT(31)

#define DMA_MODE_SWR            BIT(0)
#define DMA_CONTROL_ST          BIT(0)
#define DMA_CONTROL_SR          BIT(0)

#define DMA_INT_TIE             BIT(0)
#define DMA_INT_RIE             BIT(6)
#define DMA_INT_FBE             BIT(12)
#define DMA_INT_AIE             BIT(14)
#define DMA_INT_NIE             BIT(15)

#define DMA_STATUS_TI           BIT(0)
#define DMA_STATUS_RI           BIT(6)
#define DMA_STATUS_FBE          BIT(12)
#define DMA_STATUS_AIS          BIT(14)
#define DMA_STATUS_NIS          BIT(15)

/* Normal (ring mode) descriptor. */
#define DES3_OWN                BIT(31)
#define DES3_CTXT               BIT(30)
#define DES3_FD                 BIT(29)
#define DES3_LD                 BIT(28)
#define DES3_ES                 BIT(15)
#define RDES3_BUF1V             BIT(24)

/* MII_ADDR fields. */
#define MII_ADDR_GBUSY          BIT(0)
#define MII_ADDR_C45E           BIT(1)
#define MII_GOC_READ            (3u << 2)
#define MII_GOC_WRITE           (1u << 2)

#define CMDLINE_BASE            "-M linkedsemi_c -m 128M -bios none"

typedef struct DWMACDesc {
    uint32_t des0;
    uint32_t des1;
    uint32_t des2;
    uint32_t des3;
} DWMACDesc;

static const uint8_t host_mac[ETH_ALEN] = {
    0x02, 0x00, 0x00, 0x00, 0x00, 0x10
};
static const uint8_t our_mac[ETH_ALEN] = {
    0x02, 0x00, 0x00, 0x00, 0x00, 0x01
};
static const uint8_t bad_mac[ETH_ALEN] = {
    0x02, 0x00, 0x00, 0x00, 0x00, 0x02
};
static const uint8_t bcast_mac[ETH_ALEN] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

/* ------------------------------------------------------------------ */
/* Register / descriptor access                                        */
/* ------------------------------------------------------------------ */

static uint32_t dwmac_readl(QTestState *qts, uint32_t offset)
{
    return qtest_readl(qts, GMAC_BASE + offset);
}

static void dwmac_writel(QTestState *qts, uint32_t offset, uint32_t value)
{
    qtest_writel(qts, GMAC_BASE + offset, value);
}

static void desc_write(QTestState *qts, uint64_t addr, const DWMACDesc *desc)
{
    DWMACDesc le;

    le.des0 = cpu_to_le32(desc->des0);
    le.des1 = cpu_to_le32(desc->des1);
    le.des2 = cpu_to_le32(desc->des2);
    le.des3 = cpu_to_le32(desc->des3);
    qtest_memwrite(qts, addr, &le, sizeof(le));
}

static void desc_read(QTestState *qts, uint64_t addr, DWMACDesc *desc)
{
    DWMACDesc le;

    qtest_memread(qts, addr, &le, sizeof(le));
    desc->des0 = le32_to_cpu(le.des0);
    desc->des1 = le32_to_cpu(le.des1);
    desc->des2 = le32_to_cpu(le.des2);
    desc->des3 = le32_to_cpu(le.des3);
}

static void desc_init(DWMACDesc *desc, uint64_t buf, uint32_t len,
                      uint32_t flags)
{
    memset(desc, 0, sizeof(*desc));
    desc->des0 = (uint32_t)buf;
    desc->des1 = (uint32_t)(buf >> 32);
    desc->des2 = len;
    desc->des3 = flags | DES3_OWN;
}

static bool desc_is_owned(QTestState *qts, uint64_t addr)
{
    DWMACDesc desc;

    desc_read(qts, addr, &desc);
    return !!(desc.des3 & DES3_OWN);
}

static void set_mac_addr0(QTestState *qts, const uint8_t mac[ETH_ALEN])
{
    dwmac_writel(qts, R_MAC_ADDR0_HIGH,
                 MAC_ADDR_HI_AE | (mac[5] << 8) | mac[4]);
    dwmac_writel(qts, R_MAC_ADDR0_LOW,
                 (mac[3] << 24) | (mac[2] << 16) | (mac[1] << 8) | mac[0]);
}

static void set_ring_base(QTestState *qts, uint32_t hi_off, uint32_t lo_off,
                          uint64_t base)
{
    dwmac_writel(qts, hi_off, base >> 32);
    dwmac_writel(qts, lo_off, (uint32_t)base);
}

static bool plic_irq_pending(QTestState *qts, int irq)
{
    uint32_t pending = qtest_readl(qts, PLIC_PENDING_BASE + (irq / 32) * 4);

    return !!(pending & (1u << (irq % 32)));
}

static bool wait_status(QTestState *qts, uint32_t mask)
{
    gint64 deadline = g_get_monotonic_time() +
                      TIMEOUT_SECONDS * G_TIME_SPAN_SECOND;

    do {
        if (dwmac_readl(qts, R_DMA_CH0_STATUS) & mask) {
            return true;
        }
        qtest_clock_step(qts, 1000);
        g_usleep(1000);
    } while (g_get_monotonic_time() < deadline);

    g_message("%s: timeout waiting for status 0x%x", __func__, mask);
    return false;
}

static bool wait_desc_released(QTestState *qts, uint64_t addr)
{
    gint64 deadline = g_get_monotonic_time() +
                      TIMEOUT_SECONDS * G_TIME_SPAN_SECOND;

    do {
        if (!desc_is_owned(qts, addr)) {
            return true;
        }
        qtest_clock_step(qts, 1000);
        g_usleep(1000);
    } while (g_get_monotonic_time() < deadline);

    g_message("%s: timeout waiting for descriptor @0x%" PRIx64,
              __func__, addr);
    return false;
}

/* ------------------------------------------------------------------ */
/* MDIO helpers                                                        */
/* ------------------------------------------------------------------ */

static uint16_t phy_read(QTestState *qts, unsigned pa, unsigned reg)
{
    dwmac_writel(qts, R_MII_ADDR,
                 MII_ADDR_GBUSY | MII_GOC_READ | (pa << 21) | (reg << 16));
    g_assert_cmphex(dwmac_readl(qts, R_MII_ADDR) & MII_ADDR_GBUSY, ==, 0);
    return dwmac_readl(qts, R_MII_DATA) & 0xffff;
}

static void phy_write(QTestState *qts, unsigned pa, unsigned reg,
                      uint16_t value)
{
    dwmac_writel(qts, R_MII_DATA, value);
    dwmac_writel(qts, R_MII_ADDR,
                 MII_ADDR_GBUSY | MII_GOC_WRITE | (pa << 21) | (reg << 16));
    g_assert_cmphex(dwmac_readl(qts, R_MII_ADDR) & MII_ADDR_GBUSY, ==, 0);
}

/* ------------------------------------------------------------------ */
/* Test: identifiction and reset values                                */
/* ------------------------------------------------------------------ */

static void test_reset(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE " -nic none");

    /* GMAC 5.20 core id, which makes the stmmac driver pick dwmac510_ops. */
    g_assert_cmphex(dwmac_readl(qts, R_GMAC_VERSION), ==, 0x52);

    /* Capability registers advertised to the driver. */
    g_assert_cmphex(dwmac_readl(qts, R_GMAC_HW_FEATURE0), ==, 0x00010027);
    g_assert_cmphex(dwmac_readl(qts, R_GMAC_HW_FEATURE1), ==, 0x00004104);
    g_assert_cmphex(dwmac_readl(qts, R_GMAC_HW_FEATURE2), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_GMAC_HW_FEATURE3), ==, 0);

    /* The version register is read-only. */
    dwmac_writel(qts, R_GMAC_VERSION, 0xdeadbeef);
    g_assert_cmphex(dwmac_readl(qts, R_GMAC_VERSION), ==, 0x52);

    /* Control state after reset. */
    g_assert_cmphex(dwmac_readl(qts, R_MAC_CONFIG), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_FRAME_FILTER), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_INT_STATUS), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_INT_EN), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_MTL_INT_STATUS), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_MTL_INT_EN), ==, 0);

    g_assert_cmphex(dwmac_readl(qts, R_DMA_MODE), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_CONTROL), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_INT_EN), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_CUR_TX_DESC), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_CUR_RX_DESC), ==, 0);

    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_BASE_HI), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_BASE), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_BASE_HI), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_BASE), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_RING_LEN), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_RING_LEN), ==, 0);

    /*
     * Device reset clears the MAC address registers; the stmmac driver
     * programs MAC_ADDR0 itself during open().
     */
    g_assert_cmphex(dwmac_readl(qts, R_MAC_ADDR0_HIGH), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_ADDR0_LOW), ==, 0);

    /*
     * Registers that are not explicitly modelled fall back to a plain
     * read/write register file, so stray driver accesses never fault.
     */
    g_assert_cmphex(dwmac_readl(qts, 0x0040), ==, 0);
    dwmac_writel(qts, 0x0040, 0xdeadbeef);
    g_assert_cmphex(dwmac_readl(qts, 0x0040), ==, 0xdeadbeef);

    qtest_quit(qts);
}

/* ------------------------------------------------------------------ */
/* Test: register read/write behaviour                                 */
/* ------------------------------------------------------------------ */

static void test_registers(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE " -nic none");

    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_RE | MAC_CONFIG_TE);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_CONFIG), ==,
                    MAC_CONFIG_RE | MAC_CONFIG_TE);

    dwmac_writel(qts, R_MAC_FRAME_FILTER, MAC_FILTER_PR);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_FRAME_FILTER), ==, MAC_FILTER_PR);

    set_mac_addr0(qts, our_mac);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_ADDR0_HIGH),
                    ==, MAC_ADDR_HI_AE | (our_mac[5] << 8) | our_mac[4]);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_ADDR0_LOW),
                    ==, (our_mac[3] << 24) | (our_mac[2] << 16) |
                        (our_mac[1] << 8) | our_mac[0]);

    /* RBSZ lives in DMA_CH0_RX_CONTROL[14:1]. */
    dwmac_writel(qts, R_DMA_CH0_RX_CONTROL, TEST_RBSZ << 1);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_CONTROL), ==,
                    TEST_RBSZ << 1);

    set_ring_base(qts, R_DMA_CH0_TX_BASE_HI, R_DMA_CH0_TX_BASE,
                  DESC_ADDR + 0x1000);
    set_ring_base(qts, R_DMA_CH0_RX_BASE_HI, R_DMA_CH0_RX_BASE,
                  DESC_ADDR + 0x2000);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_BASE_HI), ==,
                    (DESC_ADDR + 0x1000) >> 32);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_BASE), ==,
                    (uint32_t)(DESC_ADDR + 0x1000));
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_BASE_HI), ==,
                    (DESC_ADDR + 0x2000) >> 32);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_BASE), ==,
                    (uint32_t)(DESC_ADDR + 0x2000));

    /* Ring lengths are encoded as length - 1. */
    dwmac_writel(qts, R_DMA_CH0_TX_RING_LEN, 3);
    dwmac_writel(qts, R_DMA_CH0_RX_RING_LEN, 7);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_RING_LEN), ==, 3);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_RING_LEN), ==, 7);

    /* Interrupt enable is readable. */
    dwmac_writel(qts, R_DMA_CH0_INT_EN, DMA_INT_RIE | DMA_INT_NIE);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_INT_EN), ==,
                    DMA_INT_RIE | DMA_INT_NIE);

    /*
     * Interrupt status registers are RW1C: writing ones to a cleared
     * register must not latch anything, and the IRQ line stays low.
     */
    dwmac_writel(qts, R_DMA_CH0_STATUS, 0xffffffff);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS), ==, 0);
    g_assert_false(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    dwmac_writel(qts, R_MAC_INT_STATUS, 0xffffffff);
    g_assert_cmphex(dwmac_readl(qts, R_MAC_INT_STATUS), ==, 0);
    dwmac_writel(qts, R_MTL_INT_STATUS, 0xffffffff);
    g_assert_cmphex(dwmac_readl(qts, R_MTL_INT_STATUS), ==, 0);

    qtest_quit(qts);
}

/* ------------------------------------------------------------------ */
/* Test: DMA software reset                                            */
/* ------------------------------------------------------------------ */

static void test_soft_reset(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE " -nic none");

    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_RE | MAC_CONFIG_TE);
    dwmac_writel(qts, R_DMA_CH0_INT_EN, DMA_INT_TIE | DMA_INT_NIE);
    dwmac_writel(qts, R_DMA_CH0_TX_RING_LEN, 15);
    dwmac_writel(qts, R_DMA_CH0_RX_RING_LEN, 15);
    set_ring_base(qts, R_DMA_CH0_TX_BASE_HI, R_DMA_CH0_TX_BASE, DESC_ADDR);
    set_ring_base(qts, R_DMA_CH0_RX_BASE_HI, R_DMA_CH0_RX_BASE, DATA_ADDR);

    /* SWR self-clears immediately, like the hardware. */
    dwmac_writel(qts, R_DMA_MODE, DMA_MODE_SWR);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_MODE) & DMA_MODE_SWR, ==, 0);

    /* All DMA/channel registers are cleared by the reset. */
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_BASE_HI), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_BASE), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_BASE_HI), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_BASE), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_TX_RING_LEN), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_RX_RING_LEN), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_INT_EN), ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS), ==, 0);

    /* The MAC control registers are not touched by the DMA reset. */
    g_assert_cmphex(dwmac_readl(qts, R_MAC_CONFIG), ==,
                    MAC_CONFIG_RE | MAC_CONFIG_TE);

    qtest_quit(qts);
}

/* ------------------------------------------------------------------ */
/* Test: MDIO / internal clause 22 PHY                                 */
/* ------------------------------------------------------------------ */

static void test_mdio(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE " -nic none");
    uint32_t addr;

    /* Only the low 16 bits of MII_DATA carry clause 22 data. */
    g_assert_cmphex(phy_read(qts, 0, MII_PHYID1), ==, 0x0022);
    g_assert_cmphex(phy_read(qts, 0, MII_PHYID2), ==, 0x1550);

    /*
     * The emulated link is up from reset, so BMSR reports link and
     * auto-negotiation complete, and the 1000BASE-T status register
     * reports a 1000BASE-T full duplex partner.
     */
    g_assert_cmphex(phy_read(qts, 0, MII_BMSR), ==,
                    MII_BMSR_100TX_FD | MII_BMSR_100TX_HD |
                    MII_BMSR_10T_FD | MII_BMSR_10T_HD |
                    MII_BMSR_EXTSTAT | MII_BMSR_AN_COMP |
                    MII_BMSR_AUTONEG | MII_BMSR_LINK_ST);
    g_assert_cmphex(phy_read(qts, 0, MII_STAT1000), ==, 0x0c00 | 0x3000);

    /* Clause 22 register writes are stored and read back. */
    phy_write(qts, 0, MII_BMCR, MII_BMCR_AUTOEN | MII_BMCR_FD |
                              MII_BMCR_SPEED1000);
    g_assert_cmphex(phy_read(qts, 0, MII_BMCR), ==,
                    MII_BMCR_AUTOEN | MII_BMCR_FD | MII_BMCR_SPEED1000);

    /* Every PHY address is backed by the same model. */
    g_assert_cmphex(phy_read(qts, 3, MII_PHYID1), ==, 0x0022);
    g_assert_cmphex(phy_read(qts, 31, MII_PHYID2), ==, 0x1550);

    /* GBUSY always self-clears once the transaction has completed. */
    dwmac_writel(qts, R_MII_ADDR,
                 MII_ADDR_GBUSY | MII_GOC_READ | (MII_PHYID1 << 16));
    addr = dwmac_readl(qts, R_MII_ADDR);
    g_assert_cmphex(addr & MII_ADDR_GBUSY, ==, 0);

    /* Clause 45 is not implemented: the cycle completes with no data. */
    dwmac_writel(qts, R_MII_DATA, 0xffff);
    dwmac_writel(qts, R_MII_ADDR,
                 MII_ADDR_GBUSY | MII_ADDR_C45E | MII_GOC_READ);
    g_assert_cmphex(dwmac_readl(qts, R_MII_ADDR) & MII_ADDR_GBUSY, ==, 0);
    g_assert_cmphex(dwmac_readl(qts, R_MII_DATA), ==, 0);

    qtest_quit(qts);
}

/* ------------------------------------------------------------------ */
/* Test: interrupt line level and DMA fault reporting                  */
/* ------------------------------------------------------------------ */

static void test_irq_fault(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE " -nic none");

    /* Enable TX so the descriptor engine will run. */
    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_TE);
    dwmac_writel(qts, R_DMA_CH0_TX_RING_LEN, 0);   /* one descriptor */
    set_ring_base(qts, R_DMA_CH0_TX_BASE_HI, R_DMA_CH0_TX_BASE,
                  BAD_DMA_ADDR);
    dwmac_writel(qts, R_DMA_CH0_TX_TAIL, 1);

    /* The descriptor read fails, which latches a fatal bus error. */
    g_assert_true(wait_status(qts, DMA_STATUS_FBE | DMA_STATUS_AIS));
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS) &
                    (DMA_STATUS_FBE | DMA_STATUS_AIS), ==,
                    DMA_STATUS_FBE | DMA_STATUS_AIS);

    /* The sources are not enabled yet, so the IRQ line stays low. */
    g_assert_false(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    /* Enabling the sources recomputes the level and asserts the line. */
    dwmac_writel(qts, R_DMA_CH0_INT_EN,
                 DMA_INT_FBE | DMA_INT_AIE | DMA_INT_NIE);
    g_assert_true(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    /* RW1C clears the status and deasserts the level-triggered line. */
    dwmac_writel(qts, R_DMA_CH0_STATUS, DMA_STATUS_FBE | DMA_STATUS_AIS);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS), ==, 0);
    g_assert_false(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    qtest_quit(qts);
}

#ifndef _WIN32

/* ------------------------------------------------------------------ */
/* Socket backend helpers                                              */
/* ------------------------------------------------------------------ */

static int *socket_test_init(GString *cmd_line)
{
    int *sv = g_new(int, 2);

    g_assert_cmpint(socketpair(PF_UNIX, SOCK_STREAM, 0, sv), ==, 0);
    g_string_append_printf(cmd_line, " -nic socket,fd=%d", sv[1]);
    return sv;
}

static bool socket_wait_readable(int fd)
{
    fd_set rfds;
    struct timeval tv = { .tv_sec = TIMEOUT_SECONDS };

    FD_ZERO(&rfds);
    FD_SET(fd, &rfds);
    return select(fd + 1, &rfds, NULL, NULL, &tv) == 1;
}

static bool socket_readable_within(int fd, int msec)
{
    fd_set rfds;
    struct timeval tv = { .tv_sec = msec / 1000,
                          .tv_usec = (msec % 1000) * 1000 };

    FD_ZERO(&rfds);
    FD_SET(fd, &rfds);
    return select(fd + 1, &rfds, NULL, NULL, &tv) == 1;
}

static void socket_recv_all(int fd, void *buf, size_t len)
{
    size_t done = 0;

    while (done < len) {
        ssize_t r;

        g_assert_true(socket_wait_readable(fd));
        r = recv(fd, (char *)buf + done, len - done, 0);
        g_assert_cmpint(r, >, 0);
        done += r;
    }
}

static void socket_send_frame(int fd, const uint8_t *frame, size_t len)
{
    uint32_t be_len = htonl(len);
    struct iovec iov[2] = {
        { .iov_base = &be_len, .iov_len = sizeof(be_len) },
        { .iov_base = (void *)frame, .iov_len = len },
    };

    g_assert_cmpint(iov_send(fd, iov, 2, 0, sizeof(be_len) + len), ==,
                    sizeof(be_len) + len);
}

static size_t socket_recv_frame(int fd, uint8_t *buf, size_t bufsize)
{
    uint32_t be_len;
    size_t len;

    socket_recv_all(fd, &be_len, sizeof(be_len));
    len = ntohl(be_len);
    g_assert_cmpuint(len, <=, bufsize);
    socket_recv_all(fd, buf, len);
    return len;
}

static void qmp_set_link(QTestState *qts, const char *name, bool up)
{
    QDict *resp;

    if (up) {
        resp = qtest_qmp(qts, "{'execute': 'set_link', 'arguments': "
                              "{'name': %s, 'up': true}}", name);
    } else {
        resp = qtest_qmp(qts, "{'execute': 'set_link', 'arguments': "
                              "{'name': %s, 'up': false}}", name);
    }

    g_assert_nonnull(resp);
    if (qdict_haskey(resp, "error")) {
        QDict *err = qdict_get_qdict(resp, "error");

        g_message("set_link('%s') failed: %s", name,
                  qdict_get_str(err, "desc"));
    }
    g_assert_false(qdict_haskey(resp, "error"));
    qobject_unref(resp);
}

/* Ethernet frame with a deterministic payload. */
static void build_frame(uint8_t *frame, const uint8_t *dst, uint8_t tag)
{
    int i;

    memcpy(frame, dst, ETH_ALEN);
    memcpy(frame + ETH_ALEN, host_mac, ETH_ALEN);
    frame[12] = 0x08;
    frame[13] = 0x00;
    for (i = ETH_HLEN; i < TEST_FRAME_LEN; i++) {
        frame[i] = tag + i;
    }
}

/* Same algorithm as net_crc32_le() in net/net.c. */
static uint32_t test_crc32_le(const uint8_t *p, size_t len)
{
    uint32_t crc = 0xffffffff;
    size_t i;
    int j;

    for (i = 0; i < len; i++) {
        uint8_t b = p[i];

        for (j = 0; j < 8; j++) {
            int carry = (crc & 1) ^ (b & 1);

            crc >>= 1;
            b >>= 1;
            if (carry) {
                crc ^= 0xedb88320u;
            }
        }
    }
    return crc;
}

/* ------------------------------------------------------------------ */
/* Test: transmit path                                                 */
/* ------------------------------------------------------------------ */

static void test_tx(void)
{
    g_autoptr(GString) cmd_line = g_string_new(CMDLINE_BASE);
    int *sv = socket_test_init(cmd_line);
    QTestState *qts = qtest_init(cmd_line->str);
    uint8_t frame[TEST_FRAME_LEN];
    uint8_t buf[TEST_FRAME_LEN];
    DWMACDesc desc;
    uint64_t desc0 = DESC_ADDR;
    uint64_t desc1 = DESC_ADDR + 16;
    uint64_t desc2 = DESC_ADDR + 32;
    uint8_t short_frame[20];

    close(sv[1]);

    build_frame(frame, bcast_mac, 0x40);
    qtest_memwrite(qts, DATA_ADDR, frame, 32);
    qtest_memwrite(qts, DATA2_ADDR, frame + 32, TEST_FRAME_LEN - 32);

    /*
     * One frame split over two buffers: FD on the first descriptor,
     * LD on the second one.
     */
    desc_init(&desc, DATA_ADDR, 32, DES3_FD);
    desc_write(qts, desc0, &desc);
    desc_init(&desc, DATA2_ADDR, TEST_FRAME_LEN - 32, DES3_LD);
    desc_write(qts, desc1, &desc);

    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_TE);
    dwmac_writel(qts, R_DMA_CH0_INT_EN, DMA_INT_TIE | DMA_INT_NIE);
    dwmac_writel(qts, R_DMA_CH0_TX_RING_LEN, 3);   /* four descriptors */
    set_ring_base(qts, R_DMA_CH0_TX_BASE_HI, R_DMA_CH0_TX_BASE, DESC_ADDR);
    dwmac_writel(qts, R_DMA_CH0_TX_TAIL, 2);

    g_assert_true(wait_status(qts, DMA_STATUS_TI));
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS) & DMA_STATUS_NIS,
                    ==, DMA_STATUS_NIS);
    g_assert_true(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    /* Descriptors are handed back with OWN cleared and FD/LD preserved. */
    desc_read(qts, desc0, &desc);
    g_assert_cmphex(desc.des3 & DES3_OWN, ==, 0);
    g_assert_cmphex(desc.des3 & (DES3_FD | DES3_LD), ==, DES3_FD);
    g_assert_cmphex(desc.des0, ==, (uint32_t)DATA_ADDR);
    desc_read(qts, desc1, &desc);
    g_assert_cmphex(desc.des3 & DES3_OWN, ==, 0);
    g_assert_cmphex(desc.des3 & (DES3_FD | DES3_LD), ==, DES3_LD);

    /* The frame is delivered to the backend unmodified. */
    g_assert_cmpuint(socket_recv_frame(sv[0], buf, sizeof(buf)), ==,
                     TEST_FRAME_LEN);
    g_assert_cmpmem(buf, TEST_FRAME_LEN, frame, TEST_FRAME_LEN);

    /* RW1C clears TI/NIS and drops the interrupt line. */
    dwmac_writel(qts, R_DMA_CH0_STATUS, DMA_STATUS_TI | DMA_STATUS_NIS);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS), ==, 0);
    g_assert_false(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    /*
     * Short frames are padded to the 60 byte Ethernet minimum (the FCS is
     * added by the backend, so only the payload is padded here).
     */
    memset(short_frame, 0xa5, sizeof(short_frame));
    qtest_memwrite(qts, DATA_ADDR, short_frame, sizeof(short_frame));
    desc_init(&desc, DATA_ADDR, sizeof(short_frame), DES3_FD | DES3_LD);
    desc_write(qts, desc2, &desc);
    dwmac_writel(qts, R_DMA_CH0_TX_TAIL, 3);

    g_assert_true(wait_status(qts, DMA_STATUS_TI));
    memset(buf, 0xff, sizeof(buf));
    g_assert_cmpuint(socket_recv_frame(sv[0], buf, sizeof(buf)), ==, 60);
    g_assert_cmpmem(buf, sizeof(short_frame), short_frame,
                    sizeof(short_frame));
    g_assert_true(buffer_is_zero(buf + sizeof(short_frame),
                                 60 - sizeof(short_frame)));

    qtest_quit(qts);
    close(sv[0]);
    g_free(sv);
}

/*
 * A frame larger than the 16 KiB defensive limit is dropped, is not handed
 * to the backend, and is reported to the driver through the error summary
 * bit of its last descriptor only.
 */
static void test_tx_oversize(void)
{
    g_autoptr(GString) cmd_line = g_string_new(CMDLINE_BASE);
    int *sv = socket_test_init(cmd_line);
    QTestState *qts = qtest_init(cmd_line->str);
    const uint32_t seg_len = 9000;   /* two segments: 18000 > 16384 */
    g_autofree uint8_t *chunk = g_malloc0(seg_len);
    uint64_t desc0 = DESC_ADDR;
    uint64_t desc1 = DESC_ADDR + 16;
    DWMACDesc desc;

    close(sv[1]);

    qtest_memwrite(qts, DATA_ADDR, chunk, seg_len);
    qtest_memwrite(qts, DATA2_ADDR, chunk, seg_len);

    desc_init(&desc, DATA_ADDR, seg_len, DES3_FD);
    desc_write(qts, desc0, &desc);
    desc_init(&desc, DATA2_ADDR, seg_len, DES3_LD);
    desc_write(qts, desc1, &desc);

    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_TE);
    dwmac_writel(qts, R_DMA_CH0_INT_EN, DMA_INT_TIE | DMA_INT_NIE);
    dwmac_writel(qts, R_DMA_CH0_TX_RING_LEN, 1);   /* two descriptors */
    set_ring_base(qts, R_DMA_CH0_TX_BASE_HI, R_DMA_CH0_TX_BASE, DESC_ADDR);
    dwmac_writel(qts, R_DMA_CH0_TX_TAIL, 1);

    g_assert_true(wait_status(qts, DMA_STATUS_TI));

    /* Both descriptors are returned; only the last one reports the error. */
    desc_read(qts, desc0, &desc);
    g_assert_cmphex(desc.des3 & DES3_OWN, ==, 0);
    g_assert_cmphex(desc.des3 & (DES3_FD | DES3_LD | DES3_ES), ==, DES3_FD);
    desc_read(qts, desc1, &desc);
    g_assert_cmphex(desc.des3 & DES3_OWN, ==, 0);
    g_assert_cmphex(desc.des3 & (DES3_FD | DES3_LD | DES3_ES), ==,
                    DES3_LD | DES3_ES);

    /* Nothing was sent. */
    g_assert_false(socket_readable_within(sv[0], 200));

    qtest_quit(qts);
    close(sv[0]);
    g_free(sv);
}

/*
 * DMA start bits live in the direction-specific control registers, both at
 * bit 0: ST in DMA_CH0_TX_CONTROL (0x1104), SR in DMA_CH0_RX_CONTROL
 * (0x1108).  DMA_CH0_CONTROL (0x1100) has no start bit, so writing bit 0
 * there must not kick the transmit DMA.
 */
static void test_tx_start_bit(void)
{
    g_autoptr(GString) cmd_line = g_string_new(CMDLINE_BASE);
    int *sv = socket_test_init(cmd_line);
    QTestState *qts = qtest_init(cmd_line->str);
    uint8_t frame[TEST_FRAME_LEN];
    uint8_t buf[TEST_FRAME_LEN];
    DWMACDesc desc;
    uint64_t desc0 = DESC_ADDR;
    int i;

    close(sv[1]);

    build_frame(frame, bcast_mac, 0x55);
    qtest_memwrite(qts, DATA_ADDR, frame, TEST_FRAME_LEN);
    desc_init(&desc, DATA_ADDR, TEST_FRAME_LEN, DES3_FD | DES3_LD);
    desc_write(qts, desc0, &desc);

    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_TE);
    dwmac_writel(qts, R_DMA_CH0_INT_EN, DMA_INT_TIE | DMA_INT_NIE);
    dwmac_writel(qts, R_DMA_CH0_TX_RING_LEN, 0);   /* one descriptor */
    set_ring_base(qts, R_DMA_CH0_TX_BASE_HI, R_DMA_CH0_TX_BASE, DESC_ADDR);

    /* Bit 0 of 0x1100 is not a start bit: nothing must happen. */
    dwmac_writel(qts, R_DMA_CH0_CONTROL, DMA_CONTROL_ST);
    for (i = 0; i < 10; i++) {
        qtest_clock_step(qts, 1000);
        g_usleep(1000);
    }
    g_assert_true(desc_is_owned(qts, desc0));
    g_assert_false(socket_readable_within(sv[0], 200));

    /* DMA_CH0_TX_CONTROL.ST starts the transmit DMA. */
    dwmac_writel(qts, R_DMA_CH0_TX_CONTROL, DMA_CONTROL_ST);
    g_assert_true(wait_status(qts, DMA_STATUS_TI));
    g_assert_false(desc_is_owned(qts, desc0));
    g_assert_cmpuint(socket_recv_frame(sv[0], buf, sizeof(buf)), ==,
                     TEST_FRAME_LEN);
    g_assert_cmpmem(buf, TEST_FRAME_LEN, frame, TEST_FRAME_LEN);

    qtest_quit(qts);
    close(sv[0]);
    g_free(sv);
}

/* ------------------------------------------------------------------ */
/* Test: receive path                                                  */
/* ------------------------------------------------------------------ */

static void test_rx(void)
{
    g_autoptr(GString) cmd_line = g_string_new(CMDLINE_BASE);
    int *sv = socket_test_init(cmd_line);
    QTestState *qts = qtest_init(cmd_line->str);
    uint8_t frame[TEST_FRAME_LEN];
    uint8_t bcast[TEST_FRAME_LEN];
    uint8_t buf[TEST_RBSZ + 4];
    uint32_t fcs;
    DWMACDesc desc;
    uint64_t desc0 = DESC_ADDR;
    uint64_t desc1 = DESC_ADDR + 16;

    close(sv[1]);

    /* Program the station address used by the receive filter. */
    set_mac_addr0(qts, our_mac);
    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_RE);
    dwmac_writel(qts, R_DMA_CH0_RX_CONTROL, TEST_RBSZ << 1);
    dwmac_writel(qts, R_DMA_CH0_INT_EN, DMA_INT_RIE | DMA_INT_NIE);
    dwmac_writel(qts, R_DMA_CH0_RX_RING_LEN, 1);   /* two descriptors */
    set_ring_base(qts, R_DMA_CH0_RX_BASE_HI, R_DMA_CH0_RX_BASE, DESC_ADDR);

    desc_init(&desc, DATA_ADDR, 0, RDES3_BUF1V);
    desc_write(qts, desc0, &desc);
    desc_init(&desc, DATA2_ADDR, 0, RDES3_BUF1V);
    desc_write(qts, desc1, &desc);
    dwmac_writel(qts, R_DMA_CH0_RX_TAIL, 2);

    /*
     * A unicast frame for another station must be dropped by the MAC
     * filter; the following broadcast must land in the first descriptor.
     */
    build_frame(frame, bad_mac, 0x00);
    build_frame(bcast, bcast_mac, 0x80);
    socket_send_frame(sv[0], frame, TEST_FRAME_LEN);
    socket_send_frame(sv[0], bcast, TEST_FRAME_LEN);

    g_assert_true(wait_desc_released(qts, desc0));
    g_assert_true(dwmac_readl(qts, R_DMA_CH0_STATUS) & DMA_STATUS_RI);
    g_assert_true(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    desc_read(qts, desc0, &desc);
    g_assert_cmphex(desc.des3 & DES3_OWN, ==, 0);
    g_assert_cmphex(desc.des3 & (DES3_FD | DES3_LD), ==,
                    DES3_FD | DES3_LD);
    g_assert_cmpuint(desc.des3 & 0x7fff, ==, TEST_FRAME_LEN + 4);
    g_assert_cmphex(desc.des0, ==, 0);
    g_assert_cmphex(desc.des1, ==, 0);
    g_assert_cmphex(desc.des2, ==, 0);

    qtest_memread(qts, DATA_ADDR, buf, TEST_FRAME_LEN + 4);
    g_assert_cmpmem(buf, TEST_FRAME_LEN, bcast, TEST_FRAME_LEN);

    /* The MAC appends the 4 byte FCS, and the length includes it. */
    fcs = ~test_crc32_le(bcast, TEST_FRAME_LEN);
    {
        uint32_t got_fcs;

        qtest_memread(qts, DATA_ADDR + TEST_FRAME_LEN, &got_fcs,
                      sizeof(got_fcs));
        g_assert_cmphex(le32_to_cpu(got_fcs), ==, fcs);
    }

    /* The second descriptor is still owned by the device. */
    g_assert_true(desc_is_owned(qts, desc1));

    dwmac_writel(qts, R_DMA_CH0_STATUS, DMA_STATUS_RI | DMA_STATUS_NIS);
    g_assert_cmphex(dwmac_readl(qts, R_DMA_CH0_STATUS), ==, 0);
    g_assert_false(plic_irq_pending(qts, GMAC_PLIC_IRQ));

    /* A unicast frame for this station is accepted. */
    build_frame(frame, our_mac, 0xc0);
    socket_send_frame(sv[0], frame, TEST_FRAME_LEN);
    g_assert_true(wait_desc_released(qts, desc1));
    qtest_memread(qts, DATA2_ADDR, buf, TEST_FRAME_LEN);
    g_assert_cmpmem(buf, TEST_FRAME_LEN, frame, TEST_FRAME_LEN);

    qtest_quit(qts);
    close(sv[0]);
    g_free(sv);
}

/* ------------------------------------------------------------------ */
/* Test: link status reporting and receive gating                      */
/* ------------------------------------------------------------------ */

static void test_link(void)
{
    g_autoptr(GString) cmd_line = g_string_new(CMDLINE_BASE);
    int *sv = socket_test_init(cmd_line);
    QTestState *qts = qtest_init(cmd_line->str);
    uint8_t frame[TEST_FRAME_LEN];
    uint8_t buf[TEST_FRAME_LEN];
    DWMACDesc desc;

    close(sv[1]);

    dwmac_writel(qts, R_MAC_CONFIG, MAC_CONFIG_RE);
    dwmac_writel(qts, R_DMA_CH0_RX_CONTROL, TEST_RBSZ << 1);
    dwmac_writel(qts, R_DMA_CH0_RX_RING_LEN, 0);
    set_ring_base(qts, R_DMA_CH0_RX_BASE_HI, R_DMA_CH0_RX_BASE, DESC_ADDR);
    desc_init(&desc, DATA_ADDR, 0, RDES3_BUF1V);
    desc_write(qts, DESC_ADDR, &desc);
    dwmac_writel(qts, R_DMA_CH0_RX_TAIL, 1);

    /* The link is up by default and reported through the internal PHY. */
    g_assert_cmphex(phy_read(qts, 0, MII_BMSR) & MII_BMSR_LINK_ST, ==,
                    MII_BMSR_LINK_ST);

    qmp_set_link(qts, "linkedsemi-dwmac.0", false);
    g_assert_cmphex(phy_read(qts, 0, MII_BMSR) & MII_BMSR_LINK_ST, ==, 0);
    g_assert_cmphex(phy_read(qts, 0, MII_STAT1000) & 0x3000, ==, 0);

    /* A frame received while the link is down is not handed to the DMA. */
    build_frame(frame, bcast_mac, 0x20);
    socket_send_frame(sv[0], frame, TEST_FRAME_LEN);
    qtest_clock_step(qts, 1000);
    g_usleep(10000);
    g_assert_true(desc_is_owned(qts, DESC_ADDR));

    /* Bringing the link back up flushes the queued frame. */
    qmp_set_link(qts, "linkedsemi-dwmac.0", true);
    g_assert_cmphex(phy_read(qts, 0, MII_BMSR) & MII_BMSR_LINK_ST, ==,
                    MII_BMSR_LINK_ST);

    g_assert_true(wait_desc_released(qts, DESC_ADDR));
    qtest_memread(qts, DATA_ADDR, buf, TEST_FRAME_LEN);
    g_assert_cmpmem(buf, TEST_FRAME_LEN, frame, TEST_FRAME_LEN);

    qtest_quit(qts);
    close(sv[0]);
    g_free(sv);
}

#endif /* _WIN32 */

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-dwmac/reset", test_reset);
    qtest_add_func("/riscv/linkedsemi-dwmac/registers", test_registers);
    qtest_add_func("/riscv/linkedsemi-dwmac/soft-reset", test_soft_reset);
    qtest_add_func("/riscv/linkedsemi-dwmac/mdio", test_mdio);
    qtest_add_func("/riscv/linkedsemi-dwmac/irq-fault", test_irq_fault);

#ifndef _WIN32
    qtest_add_func("/riscv/linkedsemi-dwmac/tx", test_tx);
    qtest_add_func("/riscv/linkedsemi-dwmac/tx-oversize", test_tx_oversize);
    qtest_add_func("/riscv/linkedsemi-dwmac/tx-start", test_tx_start_bit);
    qtest_add_func("/riscv/linkedsemi-dwmac/rx", test_rx);
    qtest_add_func("/riscv/linkedsemi-dwmac/link", test_link);
#endif

    return g_test_run();
}

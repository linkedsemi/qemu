/*
 * QTests for the Linkedsemi_c SDHCI (Synopsys DWC_mshc) controller.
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
 * The controller lives on the linkedsemi_c machine; the addresses below
 * mirror hw/riscv/linkedsemi_c.c.
 */
#define SDHCI_BASE              0x0000000092000000ULL
#define PLIC_BASE               0x0000004000000000ULL
#define PLIC_PENDING_BASE       (PLIC_BASE + 0x1000)
#define SDHCI_PLIC_IRQ          60

/* Register offsets (SD Host Controller Specification v3.00). */
#define SDHC_ARGUMENT2          0x00    /* SDMA address / Argument 2 */
#define SDHC_BLKSIZE            0x04
#define SDHC_BLKCNT             0x06
#define SDHC_ARGUMENT           0x08
#define SDHC_TRNMOD             0x0C
#define SDHC_CMDREG             0x0E
#define SDHC_RSPREG0            0x10
#define SDHC_RSPREG3            0x1C
#define SDHC_BDATA              0x20
#define SDHC_PRNSTS             0x24
#define SDHC_HOSTCTL1           0x28
#define SDHC_CLKCON             0x2C
#define SDHC_SWRST              0x2F
#define SDHC_NORINTSTS          0x30
#define SDHC_NORINTSTSEN        0x34
#define SDHC_NORINTSIGEN        0x38
#define SDHC_CAPAB              0x40
#define SDHC_HCVER              0xFE

/* DWC_mshc vendor/PHY registers, modelled as an unimplemented window */
#define DWCMSHC_PHY_CNFG        0x0300
#define DWCMSHC_EMMC_CONTROL    0x052C

/* Present state register bits. */
#define SDHC_PRNSTS_CARD_INSERTED BIT(16)

/* Host control 1 register: DMA select */
#define SDHC_CTRL_ADMA2_32      0x10

/* Normal interrupt status bits. */
#define SDHC_NIS_CMDCMP         0x0001
#define SDHC_NISEN_CMDCMP       0x0001

/* Transfer mode register bits. */
#define SDHC_TRNS_BLK_CNT_EN    0x0002
#define SDHC_TRNS_ACMD23        0x0008
#define SDHC_TRNS_READ          0x0010
#define SDHC_TRNS_MULTI         0x0020

/* Command register bits. */
#define SDHC_CMD_RSP_136        (1 << 0)
#define SDHC_CMD_RSP_48         (2 << 0)
#define SDHC_CMD_RSP_48B        (3 << 0)
#define SDHC_CMD_DATA_PRESENT   (1 << 5)

/* eMMC EXT_CSD fields, see JEDEC Standard No. 84-A43. */
#define EXT_CSD_PART_CONFIG     179
#define EXT_CSD_REV             192
#define EXT_CSD_STRUCTURE       194
#define EXT_CSD_SEC_CNT         212
#define EXT_CSD_BOOT_MULT       226

/* EXT_CSD_PART_CONFIG partition access bits */
#define EXT_CSD_PART_CONFIG_ACC_DEFAULT 0
#define EXT_CSD_PART_CONFIG_ACC_BOOT0   1

/* CMD6 SWITCH access mode: write a byte of EXT_CSD */
#define EXT_CSD_ACCESS_WRITE_BYTE       3

#define EMMC_IMAGE_SIZE         (64 * 1024 * 1024)
#define EMMC_BOOT_SIZE          (1 * 1024 * 1024)
#define EMMC_BLOCK_SIZE         512

/* Clock control: internal clock enable/stable and SD clock enable. */
#define SDHC_CLOCK_ON           0x0007

/* Capabilities register bits. */
#define SDHC_CAPAB_8BIT         BIT(18)
#define SDHC_CAPAB_ADMA2        BIT(19)
#define SDHC_CAPAB_HIGHSPEED    BIT(21)
#define SDHC_CAPAB_SDMA         BIT(22)
#define SDHC_CAPAB_V33          BIT(24)

#define CMDLINE_BASE            "-M linkedsemi_c -m 128M -bios none -nic none"

static char *emmc_path;

static uint16_t sdhci_readw(QTestState *qts, uint32_t off)
{
    return qtest_readw(qts, SDHCI_BASE + off);
}

static uint32_t sdhci_readl(QTestState *qts, uint32_t off)
{
    return qtest_readl(qts, SDHCI_BASE + off);
}

static uint64_t sdhci_readq(QTestState *qts, uint32_t off)
{
    return qtest_readq(qts, SDHCI_BASE + off);
}

static void sdhci_writeb(QTestState *qts, uint32_t off, uint8_t val)
{
    qtest_writeb(qts, SDHCI_BASE + off, val);
}

static void sdhci_writew(QTestState *qts, uint32_t off, uint16_t val)
{
    qtest_writew(qts, SDHCI_BASE + off, val);
}

static void sdhci_writel(QTestState *qts, uint32_t off, uint32_t val)
{
    qtest_writel(qts, SDHCI_BASE + off, val);
}

static void sdhci_writeq(QTestState *qts, uint32_t off, uint64_t val)
{
    qtest_writeq(qts, SDHCI_BASE + off, val);
}

static bool plic_irq_pending(QTestState *qts, int irq)
{
    uint32_t pending = qtest_readl(qts, PLIC_PENDING_BASE + (irq / 32) * 4);

    return !!(pending & (1u << (irq % 32)));
}

/* Program the command registers and issue the command. */
static void sdhci_cmd_regs(QTestState *qts, uint16_t blksize, uint16_t blkcnt,
                           uint32_t argument, uint16_t trnmod, uint16_t cmdreg)
{
    sdhci_writew(qts, SDHC_BLKSIZE, blksize);
    sdhci_writew(qts, SDHC_BLKCNT, blkcnt);
    sdhci_writel(qts, SDHC_ARGUMENT, argument);
    sdhci_writew(qts, SDHC_TRNMOD, trnmod);
    sdhci_writew(qts, SDHC_CMDREG, cmdreg);
}

/* Each issued command must complete and raise Command Complete. */
static void sdhci_wait_command(QTestState *qts)
{
    g_assert_cmphex(sdhci_readw(qts, SDHC_NORINTSTS) & SDHC_NIS_CMDCMP,
                    ==, SDHC_NIS_CMDCMP);
    sdhci_writew(qts, SDHC_NORINTSTS, SDHC_NIS_CMDCMP);
}

/* Drain @len bytes from the buffer data port (host PIO read). */
static void sdhci_read_fifo(QTestState *qts, uint8_t *buf, size_t len)
{
    size_t i = 0;

    while (i < len) {
        uint32_t value = sdhci_readl(qts, SDHC_BDATA);
        unsigned j;

        for (j = 0; j < 4 && i < len; j++, i++) {
            buf[i] = (value >> (j * 8)) & 0xff;
        }
    }
}

/* Feed @len bytes to the buffer data port (host PIO write). */
static void sdhci_write_fifo(QTestState *qts, const uint8_t *buf, size_t len)
{
    size_t i = 0;

    while (i < len) {
        uint32_t value = 0;
        unsigned j;

        for (j = 0; j < 4 && i < len; j++, i++) {
            value |= (uint32_t)buf[i] << (j * 8);
        }
        sdhci_writel(qts, SDHC_BDATA, value);
    }
}

/*
 * Bring the soldered eMMC up the same way a driver does: idle, power up,
 * identify, select, then read the EXT_CSD.
 */
static void emmc_init(QTestState *qts, uint32_t expected_sectors)
{
    uint8_t ext_csd[EMMC_BLOCK_SIZE];
    uint32_t sectors;

    sdhci_writew(qts, SDHC_CLKCON, SDHC_CLOCK_ON);
    sdhci_writew(qts, SDHC_NORINTSTSEN, SDHC_NISEN_CMDCMP);

    /* CMD0: GO_IDLE_STATE */
    sdhci_cmd_regs(qts, 0, 0, 0, 0, 0 << 8);
    sdhci_wait_command(qts);

    /* CMD1: SEND_OP_COND, all voltages and power-up bit set */
    sdhci_cmd_regs(qts, 0, 0, 0x40ff8080, 0, (1 << 8) | SDHC_CMD_RSP_48);
    sdhci_wait_command(qts);
    g_assert_cmphex(sdhci_readl(qts, SDHC_RSPREG0) & BIT(31), ==, BIT(31));

    /* CMD2: ALL_SEND_CID */
    sdhci_cmd_regs(qts, 0, 0, 0, 0, (2 << 8) | SDHC_CMD_RSP_136);
    sdhci_wait_command(qts);

    /* CMD3: SET_RELATIVE_ADDR, RCA 0x0001 */
    sdhci_cmd_regs(qts, 0, 0, 0x00010000, 0, (3 << 8) | SDHC_CMD_RSP_48);
    sdhci_wait_command(qts);

    /* CMD9: SEND_CSD, which identifies an eMMC (v4.3 with EXT_CSD) */
    sdhci_cmd_regs(qts, 0, 0, 0x00010000, 0, (9 << 8) | SDHC_CMD_RSP_136);
    sdhci_wait_command(qts);
    g_assert_cmphex((sdhci_readl(qts, SDHC_RSPREG3) >> 16) & 0xc0,
                    ==, 0xc0);

    /* CMD7: SELECT_CARD */
    sdhci_cmd_regs(qts, 0, 0, 0x00010000, 0, (7 << 8) | SDHC_CMD_RSP_48B);
    sdhci_wait_command(qts);

    /* CMD8: SEND_EXT_CSD, 512 bytes of card properties */
    sdhci_cmd_regs(qts, EMMC_BLOCK_SIZE, 1, 0, SDHC_TRNS_READ,
                   (8 << 8) | SDHC_CMD_RSP_48 | SDHC_CMD_DATA_PRESENT);
    sdhci_wait_command(qts);
    sdhci_read_fifo(qts, ext_csd, sizeof(ext_csd));

    g_assert_cmphex(ext_csd[EXT_CSD_STRUCTURE], ==, 2);
    g_assert_cmphex(ext_csd[EXT_CSD_REV], ==, 3);
    sectors = ext_csd[EXT_CSD_SEC_CNT] |
              (ext_csd[EXT_CSD_SEC_CNT + 1] << 8) |
              (ext_csd[EXT_CSD_SEC_CNT + 2] << 16) |
              ((uint32_t)ext_csd[EXT_CSD_SEC_CNT + 3] << 24);
    g_assert_cmphex(sectors, ==, expected_sectors);

    /* CMD16: SET_BLOCKLEN */
    sdhci_cmd_regs(qts, 0, 0, EMMC_BLOCK_SIZE, 0, (16 << 8) | SDHC_CMD_RSP_48);
    sdhci_wait_command(qts);

    /* The soldered card is always present */
    g_assert_cmphex(sdhci_readl(qts, SDHC_PRNSTS) & SDHC_PRNSTS_CARD_INSERTED,
                    ==, SDHC_PRNSTS_CARD_INSERTED);
}

static void emmc_read_block(QTestState *qts, uint32_t addr, uint8_t *buf)
{
    sdhci_cmd_regs(qts, EMMC_BLOCK_SIZE, 0, addr, SDHC_TRNS_READ,
                   (17 << 8) | SDHC_CMD_RSP_48 | SDHC_CMD_DATA_PRESENT);
    sdhci_wait_command(qts);
    sdhci_read_fifo(qts, buf, EMMC_BLOCK_SIZE);
}

static void emmc_write_block(QTestState *qts, uint32_t addr,
                             const uint8_t *buf)
{
    sdhci_cmd_regs(qts, EMMC_BLOCK_SIZE, 0, addr, 0,
                   (24 << 8) | SDHC_CMD_RSP_48 | SDHC_CMD_DATA_PRESENT);
    sdhci_wait_command(qts);
    sdhci_write_fifo(qts, buf, EMMC_BLOCK_SIZE);
}

/* CMD8: SEND_EXT_CSD */
static void emmc_read_ext_csd(QTestState *qts, uint8_t *ext_csd)
{
    sdhci_cmd_regs(qts, EMMC_BLOCK_SIZE, 1, 0, SDHC_TRNS_READ,
                   (8 << 8) | SDHC_CMD_RSP_48 | SDHC_CMD_DATA_PRESENT);
    sdhci_wait_command(qts);
    sdhci_read_fifo(qts, ext_csd, EMMC_BLOCK_SIZE);
}

/* CMD6: SWITCH, select an eMMC partition through EXT_CSD_PART_CONFIG */
static void emmc_switch_partition(QTestState *qts, unsigned access)
{
    uint32_t arg = (EXT_CSD_ACCESS_WRITE_BYTE << 24) |
                   (EXT_CSD_PART_CONFIG << 16) |
                   (access << 8);

    sdhci_cmd_regs(qts, 0, 0, arg, 0, (6 << 8) | SDHC_CMD_RSP_48B);
    sdhci_wait_command(qts);
}

/* Distinct, deterministic content for the first block of each area */
static void emmc_area_pattern(uint8_t *buf, unsigned area)
{
    int i;

    for (i = 0; i < EMMC_BLOCK_SIZE; i++) {
        buf[i] = (area << 6) | (i & 0x3f);
    }
}

/*
 * The host reports the SDHCI v3.00 register set (the mode the DWC_mshc core
 * boots in) and the capabilities the machine advertises to the guest.
 */
static void test_version_and_capabilities(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);
    uint64_t capab;

    /* Version register: low byte is the spec version (2 => v3.00) */
    g_assert_cmphex(sdhci_readw(qts, SDHC_HCVER) & 0xff, ==, 2);

    capab = sdhci_readq(qts, SDHC_CAPAB);
    g_assert_cmphex(capab & SDHC_CAPAB_8BIT, ==, SDHC_CAPAB_8BIT);
    g_assert_cmphex(capab & SDHC_CAPAB_ADMA2, ==, SDHC_CAPAB_ADMA2);
    g_assert_cmphex(capab & SDHC_CAPAB_HIGHSPEED, ==, SDHC_CAPAB_HIGHSPEED);
    g_assert_cmphex(capab & SDHC_CAPAB_SDMA, ==, SDHC_CAPAB_SDMA);
    g_assert_cmphex(capab & SDHC_CAPAB_V33, ==, SDHC_CAPAB_V33);

    /* Capabilities are read-only */
    sdhci_writeq(qts, SDHC_CAPAB, 0x123456789abcdef0ULL);
    g_assert_cmphex(sdhci_readq(qts, SDHC_CAPAB), ==, capab);

    qtest_quit(qts);
}

static void test_registers_and_reset(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);

    /* Block size and block count share a register */
    sdhci_writew(qts, SDHC_BLKSIZE, 512);
    g_assert_cmphex(sdhci_readw(qts, SDHC_BLKSIZE) & 0xfff, ==, 512);
    sdhci_writel(qts, SDHC_BLKSIZE, 512 | (4 << 16));
    g_assert_cmphex(sdhci_readl(qts, SDHC_BLKSIZE) & 0xffff, ==, 512);
    g_assert_cmphex(sdhci_readw(qts, SDHC_BLKSIZE + 2), ==, 4);

    sdhci_writel(qts, SDHC_ARGUMENT, 0x12345678);
    g_assert_cmphex(sdhci_readl(qts, SDHC_ARGUMENT), ==, 0x12345678);

    /* Software reset for all clears the argument register */
    sdhci_writeb(qts, SDHC_SWRST, 1);
    g_assert_cmphex(sdhci_readl(qts, SDHC_ARGUMENT), ==, 0);

    qtest_quit(qts);
}

/*
 * The DWC_mshc PHY and vendor registers live above the standard SDHCI
 * window.  They are stubbed, so accesses must not fault, reads return zero
 * and writes are ignored.
 */
static void test_vendor_window(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);

    g_assert_cmphex(sdhci_readl(qts, DWCMSHC_EMMC_CONTROL), ==, 0);
    sdhci_writel(qts, DWCMSHC_EMMC_CONTROL, 1);
    g_assert_cmphex(sdhci_readl(qts, DWCMSHC_EMMC_CONTROL), ==, 0);
    g_assert_cmphex(sdhci_readl(qts, DWCMSHC_PHY_CNFG), ==, 0);

    qtest_quit(qts);
}

/*
 * A command completion (CMD0, no response) must reach the PLIC through
 * source 60, and clearing the status bit must deassert the level-triggered
 * interrupt.
 */
static void test_command_complete_irq(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);

    sdhci_writew(qts, SDHC_CLKCON, SDHC_CLOCK_ON);
    sdhci_writew(qts, SDHC_NORINTSTSEN, SDHC_NISEN_CMDCMP);
    sdhci_writew(qts, SDHC_NORINTSIGEN, SDHC_NISEN_CMDCMP);
    g_assert_false(plic_irq_pending(qts, SDHCI_PLIC_IRQ));

    /* Transfer mode = 0, then the upper byte write of CMDREG issues CMD0 */
    sdhci_writew(qts, SDHC_TRNMOD, 0);
    sdhci_writew(qts, SDHC_CMDREG, 0);

    g_assert_cmphex(sdhci_readw(qts, SDHC_NORINTSTS) & SDHC_NIS_CMDCMP,
                    ==, SDHC_NIS_CMDCMP);
    g_assert_true(plic_irq_pending(qts, SDHCI_PLIC_IRQ));

    /* Write-one-to-clear the command complete status */
    sdhci_writew(qts, SDHC_NORINTSTS, SDHC_NIS_CMDCMP);
    g_assert_cmphex(sdhci_readw(qts, SDHC_NORINTSTS) & SDHC_NIS_CMDCMP, ==, 0);
    g_assert_false(plic_irq_pending(qts, SDHCI_PLIC_IRQ));

    qtest_quit(qts);
}

/*
 * The board's eMMC is backed by a raw image.  Exercise the full eMMC
 * identification sequence, then read and write blocks through SDHCI and
 * check that the data lands in (and comes from) the backing image.
 */
static void test_emmc_block_io(void)
{
    uint8_t pattern[EMMC_BLOCK_SIZE];
    uint8_t block[EMMC_BLOCK_SIZE];
    QTestState *qts;
    int fd, i;

    /* Preload block 0 (the 64 MiB card is byte addressed) */
    for (i = 0; i < EMMC_BLOCK_SIZE; i++) {
        pattern[i] = (i * 7 + 3) & 0xff;
    }
    fd = open(emmc_path, O_RDWR);
    g_assert_cmpint(fd, >=, 0);
    g_assert_cmpint(pwrite(fd, pattern, sizeof(pattern), 0),
                    ==, sizeof(pattern));

    qts = qtest_initf(CMDLINE_BASE
                      " -drive if=sd,file=%s,format=raw,auto-read-only=off",
                      emmc_path);
    emmc_init(qts, EMMC_IMAGE_SIZE / EMMC_BLOCK_SIZE);

    emmc_read_block(qts, 0, block);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    /* Write the next block and read it back through the controller */
    for (i = 0; i < EMMC_BLOCK_SIZE; i++) {
        pattern[i] = (0xff - i) & 0xff;
    }
    emmc_write_block(qts, EMMC_BLOCK_SIZE, pattern);
    emmc_read_block(qts, EMMC_BLOCK_SIZE, block);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    /* The guest write must be visible in the backing image */
    g_assert_cmpint(pread(fd, block, sizeof(block), EMMC_BLOCK_SIZE),
                    ==, sizeof(block));
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    close(fd);
    qtest_quit(qts);
}

/*
 * Auto CMD23: when the transfer mode enables it, the controller sends
 * SET_BLOCK_COUNT before a multi-block transfer.  The card then stops by
 * itself and must be back in the transfer state without a CMD12, so a
 * following single-block command has to work.
 */
static void test_emmc_auto_cmd23(void)
{
    uint8_t pattern[EMMC_BLOCK_SIZE];
    uint8_t block[EMMC_BLOCK_SIZE];
    uint8_t buf[2 * EMMC_BLOCK_SIZE];
    QTestState *qts;
    int fd, i;

    /* Preload a block the card has to return after the transfer ends */
    for (i = 0; i < EMMC_BLOCK_SIZE; i++) {
        pattern[i] = (i * 3 + 1) & 0xff;
    }
    fd = open(emmc_path, O_RDWR);
    g_assert_cmpint(fd, >=, 0);
    g_assert_cmpint(pwrite(fd, pattern, sizeof(pattern), 3 * EMMC_BLOCK_SIZE),
                    ==, sizeof(pattern));
    close(fd);

    qts = qtest_initf(CMDLINE_BASE
                      " -drive if=sd,file=%s,format=raw,auto-read-only=off",
                      emmc_path);
    emmc_init(qts, EMMC_IMAGE_SIZE / EMMC_BLOCK_SIZE);

    /*
     * Select ADMA2 so that writing Argument 2 does not trigger an SDMA
     * transfer; the actual transfer below is done with PIO.
     */
    sdhci_writeb(qts, SDHC_HOSTCTL1, SDHC_CTRL_ADMA2_32);

    /* CMD18 with Auto CMD23 and a block count of 2 */
    sdhci_writew(qts, SDHC_BLKSIZE, EMMC_BLOCK_SIZE);
    sdhci_writew(qts, SDHC_BLKCNT, 2);
    sdhci_writel(qts, SDHC_ARGUMENT, 0);
    /* Argument 2 holds the block count the controller sends with CMD23 */
    sdhci_writel(qts, SDHC_ARGUMENT2, 2);
    sdhci_writew(qts, SDHC_TRNMOD,
                 SDHC_TRNS_READ | SDHC_TRNS_MULTI |
                 SDHC_TRNS_BLK_CNT_EN | SDHC_TRNS_ACMD23);
    sdhci_writew(qts, SDHC_CMDREG,
                 (18 << 8) | SDHC_CMD_RSP_48 | SDHC_CMD_DATA_PRESENT);
    sdhci_wait_command(qts);
    sdhci_read_fifo(qts, buf, sizeof(buf));

    /* Only works if the card returned to the transfer state by itself */
    emmc_read_block(qts, 3 * EMMC_BLOCK_SIZE, block);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    qtest_quit(qts);
}

/*
 * With emmc-boot-partition-size set the image is laid out as
 * [boot0][boot1][user].  Check that the card reports the user area as its
 * capacity and that CMD6 SWITCH selects the right area of the image.
 */
static void test_emmc_boot_partitions(void)
{
    uint8_t ext_csd[EMMC_BLOCK_SIZE];
    uint8_t pattern[EMMC_BLOCK_SIZE];
    uint8_t block[EMMC_BLOCK_SIZE];
    const off_t area_off[3] = { 0, EMMC_BOOT_SIZE, 2 * EMMC_BOOT_SIZE };
    QTestState *qts;
    int fd, i;

    fd = open(emmc_path, O_RDWR);
    g_assert_cmpint(fd, >=, 0);

    /* Preload the first block of boot0, boot1 and the user area */
    for (i = 0; i < 3; i++) {
        emmc_area_pattern(pattern, i);
        g_assert_cmpint(pwrite(fd, pattern, sizeof(pattern), area_off[i]),
                        ==, sizeof(pattern));
    }

    qts = qtest_initf("-M linkedsemi_c,emmc-boot-partition-size=%u"
                      " -m 128M -bios none -nic none"
                      " -drive if=sd,file=%s,format=raw,auto-read-only=off",
                      (unsigned)EMMC_BOOT_SIZE, emmc_path);

    /* The user area after the boot partitions is the reported capacity */
    emmc_init(qts, (EMMC_IMAGE_SIZE - 2 * EMMC_BOOT_SIZE) / EMMC_BLOCK_SIZE);

    emmc_read_ext_csd(qts, ext_csd);
    g_assert_cmphex(ext_csd[EXT_CSD_BOOT_MULT], ==,
                    EMMC_BOOT_SIZE / (128 * 1024));
    g_assert_cmphex(ext_csd[EXT_CSD_PART_CONFIG] & 0x7, ==,
                    EXT_CSD_PART_CONFIG_ACC_DEFAULT);

    /* Accesses start in the user area, after the two boot partitions */
    emmc_read_block(qts, 0, block);
    emmc_area_pattern(pattern, 2);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    /* Boot partition 0 maps to the start of the image */
    emmc_switch_partition(qts, EXT_CSD_PART_CONFIG_ACC_BOOT0);
    emmc_read_block(qts, 0, block);
    emmc_area_pattern(pattern, 0);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    for (i = 0; i < EMMC_BLOCK_SIZE; i++) {
        pattern[i] = 0xa5 ^ i;
    }
    emmc_write_block(qts, 0, pattern);
    emmc_read_block(qts, 0, block);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));
    g_assert_cmpint(pread(fd, block, sizeof(block), area_off[0]),
                    ==, sizeof(block));
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    /* Boot partition 1 maps one boot partition into the image */
    emmc_switch_partition(qts, EXT_CSD_PART_CONFIG_ACC_BOOT0 + 1);
    emmc_read_block(qts, 0, block);
    emmc_area_pattern(pattern, 1);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    for (i = 0; i < EMMC_BLOCK_SIZE; i++) {
        pattern[i] = 0x5a ^ i;
    }
    emmc_write_block(qts, 0, pattern);
    g_assert_cmpint(pread(fd, block, sizeof(block), area_off[1]),
                    ==, sizeof(block));
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    /* Switching back reaches the untouched user area again */
    emmc_switch_partition(qts, EXT_CSD_PART_CONFIG_ACC_DEFAULT);
    emmc_read_block(qts, 0, block);
    emmc_area_pattern(pattern, 2);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    close(fd);
    qtest_quit(qts);
}

static void emmc_drive_create(void)
{
    GError *error = NULL;
    int fd;

    fd = g_file_open_tmp("linkedsemi_emmc_XXXXXX", &emmc_path, &error);
    g_assert_no_error(error);
    g_assert_cmpint(fd, >=, 0);
    g_assert_cmpint(ftruncate(fd, EMMC_IMAGE_SIZE), ==, 0);
    close(fd);
}

static void emmc_drive_destroy(void)
{
    unlink(emmc_path);
    g_free(emmc_path);
}

int main(int argc, char **argv)
{
    int ret;

    emmc_drive_create();
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("linkedsemi-sdhci/version-capabilities",
                   test_version_and_capabilities);
    qtest_add_func("linkedsemi-sdhci/registers-reset",
                   test_registers_and_reset);
    qtest_add_func("linkedsemi-sdhci/command-complete-irq",
                   test_command_complete_irq);
    qtest_add_func("linkedsemi-sdhci/vendor-window",
                   test_vendor_window);
    qtest_add_func("linkedsemi-sdhci/emmc-block-io",
                   test_emmc_block_io);
    qtest_add_func("linkedsemi-sdhci/emmc-auto-cmd23",
                   test_emmc_auto_cmd23);
    qtest_add_func("linkedsemi-sdhci/emmc-boot-partitions",
                   test_emmc_boot_partitions);

    ret = g_test_run();
    emmc_drive_destroy();
    return ret;
}

/*
 * QTests for the Linkedsemi_c SD slot (second DWC_mshc SDHCI instance).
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
 * The slot lives on the linkedsemi_c machine; the addresses below mirror
 * hw/riscv/linkedsemi_c.c and UM V0.6 3.40 (p.4764-4847).
 */
#define SD_BASE                 0x0000000001204000ULL
#define PLIC_BASE               0x0000004000000000ULL
#define PLIC_PENDING_BASE       (PLIC_BASE + 0x1000)
#define SD_PLIC_IRQ             56

/* Register offsets (SD Host Controller Specification) */
#define SDHC_ARGUMENT2          0x00
#define SDHC_BLKSIZE            0x04
#define SDHC_BLKCNT             0x06
#define SDHC_ARGUMENT           0x08
#define SDHC_TRNMOD             0x0C
#define SDHC_CMDREG             0x0E
#define SDHC_RSPREG0            0x10
#define SDHC_RSPREG1            0x14
#define SDHC_RSPREG2            0x18
#define SDHC_RSPREG3            0x1C
#define SDHC_BDATA              0x20
#define SDHC_PRNSTS             0x24
#define SDHC_HOSTCTL1           0x28
#define SDHC_CLKCON             0x2C
#define SDHC_SWRST              0x2F
#define SDHC_NORINTSTS          0x30
#define SDHC_ERRINTSTS          0x32
#define SDHC_NORINTSTSEN        0x34
#define SDHC_NORINTSIGEN        0x38
#define SDHC_CAPAB              0x40
#define SDHC_HCVER              0xFE

/* Registers above the standard SDHCI window, fenced as unimplemented */
#define SDHC_CQVER              0x180   /* Command Queue block */
#define SDHC_CQCAP              0x184
#define SDHC_MSHC_CTRL          0x508   /* DWC vendor block */
#define SDHC_EMBEDDED_CTRL      0xF6C   /* shared bus control */

/* Present state: card inserted */
#define SDHC_PRNSTS_CARD_INSERTED BIT(16)
/* Normal interrupt status: command complete */
#define SDHC_NIS_CMDCMP         0x0001
/* Command register encoding */
#define SDHC_CMD_RSP_136        (1 << 0)
#define SDHC_CMD_RSP_48         (2 << 0)
#define SDHC_CMD_RSP_48B        (3 << 0)
#define SDHC_CMD_DATA_PRESENT   (1 << 5)
/* Transfer mode */
#define SDHC_TRNS_READ          0x0010
#define SDHC_TRNS_MULTI         0x0020
/* Clock control: internal clock on/stable, SD clock on */
#define SDHC_CLOCK_ON           0x0007

#define SD_BLOCK_SIZE           512
/* Raw image behind the slot; small enough that QEMU models an SDSC card */
#define SD_IMAGE_SIZE           (16 * 1024 * 1024)

#define CMDLINE_BASE            "-M linkedsemi_c -m 128M -bios none -nic none"

static char *sd_path;

static uint16_t sd_readw(QTestState *qts, uint32_t off)
{
    return qtest_readw(qts, SD_BASE + off);
}

static uint32_t sd_readl(QTestState *qts, uint32_t off)
{
    return qtest_readl(qts, SD_BASE + off);
}

static uint64_t sd_readq(QTestState *qts, uint32_t off)
{
    return qtest_readq(qts, SD_BASE + off);
}

static void sd_writeb(QTestState *qts, uint32_t off, uint8_t val)
{
    qtest_writeb(qts, SD_BASE + off, val);
}

static void sd_writew(QTestState *qts, uint32_t off, uint16_t val)
{
    qtest_writew(qts, SD_BASE + off, val);
}

static void sd_writel(QTestState *qts, uint32_t off, uint32_t val)
{
    qtest_writel(qts, SD_BASE + off, val);
}

static void sd_writeq(QTestState *qts, uint32_t off, uint64_t val)
{
    qtest_writeq(qts, SD_BASE + off, val);
}

static bool plic_irq_pending(QTestState *qts, int irq)
{
    uint32_t pending = qtest_readl(qts, PLIC_PENDING_BASE + (irq / 32) * 4);

    return !!(pending & (1u << (irq % 32)));
}

/* Program the command registers and issue the command. */
static void sd_cmd(QTestState *qts, uint16_t blksize, uint16_t blkcnt,
                   uint32_t argument, uint16_t trnmod, uint16_t cmdreg)
{
    sd_writew(qts, SDHC_BLKSIZE, blksize);
    sd_writew(qts, SDHC_BLKCNT, blkcnt);
    sd_writel(qts, SDHC_ARGUMENT, argument);
    sd_writew(qts, SDHC_TRNMOD, trnmod);
    sd_writew(qts, SDHC_CMDREG, cmdreg);
}

/* Each issued command must complete and raise Command Complete. */
static void sd_wait_command(QTestState *qts)
{
    g_assert_cmphex(sd_readw(qts, SDHC_NORINTSTS) & SDHC_NIS_CMDCMP,
                    ==, SDHC_NIS_CMDCMP);
    sd_writew(qts, SDHC_NORINTSTS, SDHC_NIS_CMDCMP);
}

/* Drain @len bytes from the buffer data port (host PIO read). */
static void sd_read_fifo(QTestState *qts, uint8_t *buf, size_t len)
{
    size_t i = 0;

    while (i < len) {
        uint32_t value = sd_readl(qts, SDHC_BDATA);
        unsigned j;

        for (j = 0; j < 4 && i < len; j++, i++) {
            buf[i] = (value >> (j * 8)) & 0xff;
        }
    }
}

/* Feed @len bytes to the buffer data port (host PIO write). */
static void sd_write_fifo(QTestState *qts, const uint8_t *buf, size_t len)
{
    size_t i = 0;

    while (i < len) {
        uint32_t value = 0;
        unsigned j;

        for (j = 0; j < 4 && i < len; j++, i++) {
            value |= (uint32_t)buf[i] << (j * 8);
        }
        sd_writel(qts, SDHC_BDATA, value);
    }
}

/* Byte addressed card: QEMU's sd-card model reports a v1.00 (SDSC) CSD */
static bool sd_byte_addressed = true;

/*
 * Bring the card up the way a driver does: idle, voltage handshake, identify,
 * select, then set the block length.  Every step asserts completion, so a
 * regression in the controller or in the card model shows up here first.
 */
static void sd_init(QTestState *qts)
{
    uint32_t rca;
    int i;

    sd_writew(qts, SDHC_CLKCON, SDHC_CLOCK_ON);
    sd_writew(qts, SDHC_NORINTSTSEN, SDHC_NIS_CMDCMP);

    /* CMD0: GO_IDLE_STATE, no response */
    sd_cmd(qts, 0, 0, 0, 0, 0 << 8);
    sd_wait_command(qts);

    /* CMD8: SEND_IF_COND, R7 echoes the 0x1aa check pattern */
    sd_cmd(qts, 0, 0, 0x1aa, 0, (8 << 8) | SDHC_CMD_RSP_48);
    sd_wait_command(qts);
    g_assert_cmphex(sd_readl(qts, SDHC_RSPREG0) & 0xfff, ==, 0x1aa);

    /* ACMD41: SD_SEND_OP_COND, HCS set, until the card reports ready */
    for (i = 0; i < 10; i++) {
        sd_cmd(qts, 0, 0, 0, 0, (55 << 8) | SDHC_CMD_RSP_48);   /* CMD55 */
        sd_wait_command(qts);
        sd_cmd(qts, 0, 0, 0x40ff8000, 0,
               (41 << 8) | SDHC_CMD_RSP_48);                    /* ACMD41 */
        sd_wait_command(qts);
        if (sd_readl(qts, SDHC_RSPREG0) & BIT(31)) {
            break;
        }
    }
    g_assert_cmphex(sd_readl(qts, SDHC_RSPREG0) & BIT(31), ==, BIT(31));

    /* CMD2: ALL_SEND_CID, 136 bit response */
    sd_cmd(qts, 0, 0, 0, 0, (2 << 8) | SDHC_CMD_RSP_136);
    sd_wait_command(qts);

    /* CMD3: SEND_RELATIVE_ADDR, the new RCA is in the response */
    sd_cmd(qts, 0, 0, 0, 0, (3 << 8) | SDHC_CMD_RSP_48);
    sd_wait_command(qts);
    rca = (sd_readl(qts, SDHC_RSPREG0) >> 16) & 0xffff;
    g_assert_cmpuint(rca, !=, 0);

    /* CMD9: SEND_CSD, CSD_STRUCTURE is the top two bits of the response */
    sd_cmd(qts, 0, 0, rca << 16, 0, (9 << 8) | SDHC_CMD_RSP_136);
    sd_wait_command(qts);
    sd_byte_addressed = ((sd_readl(qts, SDHC_RSPREG3) >> 30) & 0x3) == 0;

    /* CMD7: SELECT_CARD */
    sd_cmd(qts, 0, 0, rca << 16, 0, (7 << 8) | SDHC_CMD_RSP_48B);
    sd_wait_command(qts);

    /* CMD16: SET_BLOCKLEN */
    sd_cmd(qts, 0, 0, SD_BLOCK_SIZE, 0, (16 << 8) | SDHC_CMD_RSP_48);
    sd_wait_command(qts);
}

/* Argument selecting @block: byte address on SDSC, block index on SDHC */
static uint32_t sd_block_arg(uint32_t block)
{
    return sd_byte_addressed ? block * SD_BLOCK_SIZE : block;
}

static void sd_read_block(QTestState *qts, uint32_t block, uint8_t *buf)
{
    sd_cmd(qts, SD_BLOCK_SIZE, 0, sd_block_arg(block), SDHC_TRNS_READ,
           (17 << 8) | SDHC_CMD_RSP_48 | SDHC_CMD_DATA_PRESENT);
    sd_wait_command(qts);
    sd_read_fifo(qts, buf, SD_BLOCK_SIZE);
}

static void sd_write_block(QTestState *qts, uint32_t block, const uint8_t *buf)
{
    sd_cmd(qts, SD_BLOCK_SIZE, 0, sd_block_arg(block), 0,
           (24 << 8) | SDHC_CMD_RSP_48 | SDHC_CMD_DATA_PRESENT);
    sd_wait_command(qts);
    sd_write_fifo(qts, buf, SD_BLOCK_SIZE);
}

/* Capability bits, SD Host Controller Specification 3.00 */
#define SDHC_CAPAB_SLOT_TYPE(v) (((v) >> 30) & 0x3)
#define SDHC_CAPAB_ASYNC_INT    BIT(29)
#define SDHC_CAPAB_V18          BIT(26)
#define SDHC_CAPAB_V30          BIT(25)
#define SDHC_CAPAB_V33          BIT(24)
#define SDHC_CAPAB_SDMA         BIT(22)
#define SDHC_CAPAB_HIGHSPEED    BIT(21)
#define SDHC_CAPAB_ADMA2        BIT(19)
#define SDHC_CAPAB_8BIT         BIT(18)
#define SDHC_CAPAB_BASECLK(v)   (((v) >> 8) & 0xff)

/*
 * Exact read-only values the machine programs, so drift in either the spec
 * version or the derived capability word is caught here: HOST_CNTRL_VERS is
 * QEMU's vendor byte 0x24 plus spec v3.00, and CAPABILITIES1 is the manual's
 * 0x2769_0a8a with ASYNC_INT (bit 29) cleared, CAPABILITIES2 all zero.
 */
#define SDHC_HCVER_SD0          0x2402
#define SDHC_CAPAB1_SD0         0x07690a8a

/*
 * The slot reports the register set QEMU's sdhci implements (v3.00; the manual
 * says v4.20, which the model cannot advertise) and the capability word the
 * machine chose for a removable 4-bit slot.
 */
static void test_version_and_capabilities(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);
    uint64_t capab;

    g_assert_cmphex(sd_readw(qts, SDHC_HCVER), ==, SDHC_HCVER_SD0);

    capab = sd_readq(qts, SDHC_CAPAB);

    /* both halves of the read-only word, not just the bits listed below */
    g_assert_cmphex(capab, ==, SDHC_CAPAB1_SD0);

    /* removable slot, 4-bit, high speed, SDMA + ADMA2, 3.3/3.0/1.8 V */
    g_assert_cmpuint(SDHC_CAPAB_SLOT_TYPE(capab), ==, 0);
    g_assert_cmphex(capab & SDHC_CAPAB_8BIT, ==, 0);
    g_assert_cmphex(capab & SDHC_CAPAB_HIGHSPEED, ==, SDHC_CAPAB_HIGHSPEED);
    g_assert_cmphex(capab & SDHC_CAPAB_ADMA2, ==, SDHC_CAPAB_ADMA2);
    g_assert_cmphex(capab & SDHC_CAPAB_SDMA, ==, SDHC_CAPAB_SDMA);
    g_assert_cmphex(capab & SDHC_CAPAB_V33, ==, SDHC_CAPAB_V33);
    g_assert_cmphex(capab & SDHC_CAPAB_V30, ==, SDHC_CAPAB_V30);
    g_assert_cmphex(capab & SDHC_CAPAB_V18, ==, SDHC_CAPAB_V18);

    /* base clock comes straight from the manual's CAPABILITIES1 reset value */
    g_assert_cmphex(SDHC_CAPAB_BASECLK(capab), ==, 0x0a);

    /* async interrupt is cleared: QEMU's model does not implement it */
    g_assert_cmphex(capab & SDHC_CAPAB_ASYNC_INT, ==, 0);

    /* no UHS-I / ADMA3: CAPABILITIES2 is all zero */
    g_assert_cmphex(capab >> 32, ==, 0);

    /* Capabilities are read-only */
    sd_writeq(qts, SDHC_CAPAB, 0x123456789abcdef0ULL);
    g_assert_cmphex(sd_readq(qts, SDHC_CAPAB), ==, capab);

    qtest_quit(qts);
}

/*
 * The Command Queue block (0x180), the DWC vendor registers (0x508) and the
 * shared bus control (0xF6C) are outside the modelled SDHCI window, so they
 * read zero and ignore writes.  That is what keeps the guest from enabling
 * features the model lacks.
 */
static void test_vendor_window_fenced(void)
{
    static const uint32_t offsets[] = {
        SDHC_CQVER, SDHC_CQCAP, SDHC_MSHC_CTRL, SDHC_EMBEDDED_CTRL,
    };
    QTestState *qts = qtest_init(CMDLINE_BASE);
    size_t i;

    for (i = 0; i < ARRAY_SIZE(offsets); i++) {
        g_assert_cmphex(sd_readl(qts, offsets[i]), ==, 0);
        sd_writel(qts, offsets[i], 0xffffffff);
        g_assert_cmphex(sd_readl(qts, offsets[i]), ==, 0);
    }

    /* the last word of the 16 KiB aperture as well */
    g_assert_cmphex(qtest_readl(qts, SD_BASE + 16 * 1024 - 4), ==, 0);

    qtest_quit(qts);
}

/*
 * The register file behaves like the eMMC instance: block size and count share
 * a word, the argument register is a plain 32 bit store, and SWRST for all
 * clears the command state.
 */
static void test_registers_and_soft_reset(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);

    sd_writew(qts, SDHC_BLKSIZE, SD_BLOCK_SIZE);
    g_assert_cmphex(sd_readw(qts, SDHC_BLKSIZE) & 0xfff, ==, SD_BLOCK_SIZE);

    sd_writel(qts, SDHC_ARGUMENT, 0x12345678);
    g_assert_cmphex(sd_readl(qts, SDHC_ARGUMENT), ==, 0x12345678);

    sd_writeb(qts, SDHC_SWRST, 1);
    g_assert_cmphex(sd_readl(qts, SDHC_ARGUMENT), ==, 0);

    qtest_quit(qts);
}

/* Without a backing image the slot is empty; with one the card is reported. */
static void test_card_detect(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);

    g_assert_cmphex(sd_readl(qts, SDHC_PRNSTS) & SDHC_PRNSTS_CARD_INSERTED,
                    ==, 0);
    qtest_quit(qts);

    qts = qtest_initf(CMDLINE_BASE
                      " -drive if=sd,index=1,file=%s,format=raw,"
                      "auto-read-only=off", sd_path);
    g_assert_cmphex(sd_readl(qts, SDHC_PRNSTS) & SDHC_PRNSTS_CARD_INSERTED,
                    ==, SDHC_PRNSTS_CARD_INSERTED);
    qtest_quit(qts);
}

/* Command completion must reach the PLIC through source 56 */
static void test_command_complete_irq(void)
{
    QTestState *qts = qtest_init(CMDLINE_BASE);

    sd_writew(qts, SDHC_CLKCON, SDHC_CLOCK_ON);
    sd_writew(qts, SDHC_NORINTSTSEN, SDHC_NIS_CMDCMP);
    sd_writew(qts, SDHC_NORINTSIGEN, SDHC_NIS_CMDCMP);
    g_assert_false(plic_irq_pending(qts, SD_PLIC_IRQ));

    sd_cmd(qts, 0, 0, 0, 0, 0 << 8);         /* CMD0 */

    g_assert_cmphex(sd_readw(qts, SDHC_NORINTSTS) & SDHC_NIS_CMDCMP,
                    ==, SDHC_NIS_CMDCMP);
    g_assert_true(plic_irq_pending(qts, SD_PLIC_IRQ));

    sd_writew(qts, SDHC_NORINTSTS, SDHC_NIS_CMDCMP);
    g_assert_cmphex(sd_readw(qts, SDHC_NORINTSTS) & SDHC_NIS_CMDCMP, ==, 0);
    g_assert_false(plic_irq_pending(qts, SD_PLIC_IRQ));

    qtest_quit(qts);
}

/*
 * The card behind the slot is a raw image.  Bring it up with the full SD
 * identification sequence, then read and write blocks through the controller
 * and check that the data lands in (and comes from) the backing image - the
 * same path a guest's mkfs/mount walks, minus the filesystem.
 */
static void test_block_io(void)
{
    uint8_t pattern[SD_BLOCK_SIZE];
    uint8_t block[SD_BLOCK_SIZE];
    QTestState *qts;
    int fd, i;

    /* Preload block 0 with something shaped like a boot sector */
    for (i = 0; i < SD_BLOCK_SIZE; i++) {
        pattern[i] = (i * 5 + 7) & 0xff;
    }
    pattern[0] = 0xeb;
    pattern[1] = 0x3c;
    pattern[2] = 0x90;
    memcpy(&pattern[3], "LSSDFS", 6);

    fd = open(sd_path, O_RDWR);
    g_assert_cmpint(fd, >=, 0);
    g_assert_cmpint(pwrite(fd, pattern, sizeof(pattern), 0),
                    ==, sizeof(pattern));

    qts = qtest_initf(CMDLINE_BASE
                      " -drive if=sd,index=1,file=%s,format=raw,"
                      "auto-read-only=off", sd_path);
    sd_init(qts);

    /* the card hands back what sits in the image */
    sd_read_block(qts, 0, block);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    /* write a block, read it back through the controller */
    for (i = 0; i < SD_BLOCK_SIZE; i++) {
        pattern[i] = (0xff - i) & 0xff;
    }
    sd_write_block(qts, 5, pattern);
    memset(block, 0, sizeof(block));
    sd_read_block(qts, 5, block);
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    /* the guest write must be visible in the backing image */
    g_assert_cmpint(pread(fd, block, sizeof(block), 5 * SD_BLOCK_SIZE),
                    ==, sizeof(block));
    g_assert_cmpmem(block, sizeof(block), pattern, sizeof(pattern));

    close(fd);
    qtest_quit(qts);
}

static void sd_drive_create(void)
{
    GError *error = NULL;
    int fd;

    fd = g_file_open_tmp("linkedsemi_sd_XXXXXX", &sd_path, &error);
    g_assert_no_error(error);
    g_assert_cmpint(fd, >=, 0);
    g_assert_cmpint(ftruncate(fd, SD_IMAGE_SIZE), ==, 0);
    close(fd);
}

static void sd_drive_destroy(void)
{
    unlink(sd_path);
    g_free(sd_path);
}

int main(int argc, char **argv)
{
    int ret;

    sd_drive_create();
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("linkedsemi-sd/version-capabilities",
                   test_version_and_capabilities);
    qtest_add_func("linkedsemi-sd/vendor-window-fenced",
                   test_vendor_window_fenced);
    qtest_add_func("linkedsemi-sd/registers-reset",
                   test_registers_and_soft_reset);
    qtest_add_func("linkedsemi-sd/card-detect", test_card_detect);
    qtest_add_func("linkedsemi-sd/command-complete-irq",
                   test_command_complete_irq);
    qtest_add_func("linkedsemi-sd/block-io", test_block_io);

    ret = g_test_run();
    sd_drive_destroy();
    return ret;
}



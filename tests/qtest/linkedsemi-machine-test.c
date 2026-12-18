/*
 * QTests for the Linkedsemi linkedsemi_c machine integration.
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
#include "qemu/bswap.h"
#include "qemu/timer.h"
#include "qemu/units.h"
#include "libqtest.h"

/*
 * This test covers the board wiring itself rather than one IP block: the
 * memory map, the reset vector, the generated device tree and the interrupt
 * routing from a device to the PLIC.  Addresses mirror hw/riscv/linkedsemi_c.c
 * and include/hw/riscv/linkedsemi_c.h.
 */
#define SRAM0_BASE          0x0000000000500000ULL
#define SRAM0_SIZE          (1 * MiB)
#define ROM_BASE            0x0000000000400000ULL
#define ROM_SIZE            (1 * MiB)
#define SRAM2_BASE          0x0000000000600000ULL
#define SRAM2_SIZE          (1 * MiB)
#define AXI2SRAM_BASE       0x00000000B0000000ULL
#define AXI2SRAM_SIZE       (128 * MiB)
#define DRAM_BASE           0x00000000C0000000ULL
#define DRAM_SIZE           (256 * MiB)
/* The runtime FDT is loaded here by riscv_load_fdt() */
#define FDT_ADDR            0x00000000C0300000ULL
/* riscv_setup_rom_reset_vec() places the ZSBL jump at the start of SRAM0 */
#define ZSBL_ADDR           0x00000000C03F8000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)
#define CLINT_BASE          0x0000004004000000ULL
#define CLINT_MTIMECMP_OFF  0x4000
#define CLINT_MTIME_OFF     (0x4000 + 0x7FF8)
#define UART_BASE           0x000000009600E000ULL
#define UART_IRQ            71
#define TEST_BASE           0x000000004C000000ULL
/* include/hw/riscv/linkedsemi_c.h */
#define TIMEBASE_FREQ       37037000

/* DW_apb_uart registers (UM 3.x, DW_apb_uart databook) */
#define UART_IER            0x04
#define UART_IIR            0x08
#define UART_LSR            0x14
#define UART_USR            0x7C

#define UART_IER_ETBEI      0x02
#define UART_IIR_THR_EMPTY  0x02
#define UART_IIR_NO_INT     0x01
#define UART_LSR_THRE       0x20
#define UART_LSR_TEMT       0x40
#define UART_USR_TFNF       0x02
#define UART_USR_TFE        0x04

/* sifive_test FINISHER_* values (hw/misc/sifive_test.c) */
#define FINISHER_PASS       0x5555

#define FDT_MAGIC           0xd00dfeed
#define FDT_BEGIN_NODE      1
#define FDT_END_NODE        2
#define FDT_PROP            3
#define FDT_NOP             4
#define FDT_END             9

#define FDT_ALIGN(x, a)     (((x) + (a) - 1) & ~((a) - 1))

/* ldl_*_p() return a signed int; zero-extend so 32-bit addresses compare */
static inline uint32_t le32(const uint8_t *p)
{
    return ldl_le_p(p);
}

static inline uint32_t be32(const uint8_t *p)
{
    return ldl_be_p(p);
}

static QTestState *machine_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

static uint32_t plic_pending_word(QTestState *qts, int irq)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32));
}

/*
 * Minimal flattened device tree reader: walk the structure block keeping
 * track of the current node path and return the first property matching
 * path/name.  The runtime FDT is read back from guest RAM, so the parser is
 * all this test needs (the test binary does not link libfdt).
 */
static const uint8_t *fdt_getprop(const uint8_t *fdt, const char *path,
                                  const char *name, uint32_t *len)
{
    uint32_t struct_off = be32(fdt + 8);
    uint32_t strings_off = be32(fdt + 12);
    uint32_t strings_size = be32(fdt + 32);
    uint32_t struct_size = be32(fdt + 36);
    const uint8_t *p = fdt + struct_off;
    const uint8_t *end = p + struct_size;
    char cur[512] = "/";
    size_t stack[32];
    int depth = 0;

    while (p + 4 <= end) {
        uint32_t tok = be32(p);

        p += 4;
        switch (tok) {
        case FDT_BEGIN_NODE: {
            const char *node = (const char *)p;
            size_t nlen = strlen(node);

            g_assert_cmpint(depth, <, ARRAY_SIZE(stack));
            stack[depth] = strlen(cur);
            if (depth > 0) {
                if (cur[strlen(cur) - 1] != '/') {
                    g_strlcat(cur, "/", sizeof(cur));
                }
                g_strlcat(cur, node, sizeof(cur));
            }
            depth++;
            p += FDT_ALIGN(nlen + 1, 4);
            break;
        }
        case FDT_END_NODE:
            g_assert_cmpint(depth, >, 0);
            depth--;
            cur[stack[depth]] = '\0';
            break;
        case FDT_PROP: {
            uint32_t plen = be32(p);
            uint32_t nameoff = be32(p + 4);

            p += 8;
            g_assert_cmpuint(nameoff, <, strings_size);
            if (depth > 0 && strcmp(cur, path) == 0 &&
                strcmp((const char *)fdt + strings_off + nameoff, name) == 0) {
                if (len) {
                    *len = plen;
                }
                return p;
            }
            p += FDT_ALIGN(plen, 4);
            break;
        }
        case FDT_NOP:
            break;
        case FDT_END:
            return NULL;
        default:
            g_assert_not_reached();
        }
    }

    return NULL;
}

static const uint8_t *fdt_require_prop(const uint8_t *fdt, const char *path,
                                       const char *name, uint32_t *len)
{
    const uint8_t *data = fdt_getprop(fdt, path, name, len);

    g_assert_nonnull(data);
    return data;
}

static void fdt_check_string(const uint8_t *fdt, const char *path,
                             const char *name, const char *expected)
{
    uint32_t len;
    const uint8_t *data = fdt_require_prop(fdt, path, name, &len);

    g_assert_cmpuint(len, ==, strlen(expected) + 1);
    g_assert_cmpstr((const char *)data, ==, expected);
}

/* First string of a stringlist property (e.g. compatible) */
static void fdt_check_string_array_first(const uint8_t *fdt, const char *path,
                                         const char *name,
                                         const char *expected)
{
    uint32_t len;
    const uint8_t *data = fdt_require_prop(fdt, path, name, &len);

    g_assert_cmpuint(len, >, strlen(expected));
    g_assert_cmpstr((const char *)data, ==, expected);
}

static void fdt_check_cells(const uint8_t *fdt, const char *path,
                            const char *name, const uint32_t *expected,
                            size_t count)
{
    uint32_t len;
    const uint8_t *data = fdt_require_prop(fdt, path, name, &len);
    size_t i;

    g_assert_cmpuint(len, ==, count * sizeof(uint32_t));
    for (i = 0; i < count; i++) {
        g_assert_cmphex(be32(data + 4 * i), ==, expected[i]);
    }
}

static void check_writable(QTestState *qts, uint64_t base, uint64_t size)
{
    uint32_t lo = 0xa5a50000 | ((base >> 20) & 0xffff);
    uint32_t hi = ~lo;

    qtest_writel(qts, base + 0x100, lo);
    g_assert_cmphex(qtest_readl(qts, base + 0x100), ==, lo);
    qtest_writel(qts, base + size - 4, hi);
    g_assert_cmphex(qtest_readl(qts, base + size - 4), ==, hi);
}

static void test_memmap(void)
{
    QTestState *qts = machine_qtest_init();

    check_writable(qts, SRAM0_BASE, SRAM0_SIZE);
    check_writable(qts, ROM_BASE, ROM_SIZE);
    check_writable(qts, SRAM2_BASE, SRAM2_SIZE);
    check_writable(qts, AXI2SRAM_BASE, AXI2SRAM_SIZE);
    check_writable(qts, DRAM_BASE, DRAM_SIZE);

    qtest_quit(qts);
}

/*
 * The reset vector must jump to the ZSBL and hand it the FDT address; this
 * also proves the ROM blob was installed at the CPU reset vector.
 */
static void test_reset_vector(void)
{
    QTestState *qts = machine_qtest_init();
    uint8_t vec[40];

    qtest_memread(qts, SRAM0_BASE, vec, sizeof(vec));

    g_assert_cmphex(le32(vec + 0), ==, 0x00000297); /* auipc t0 */
    g_assert_cmphex(le32(vec + 20), ==, 0x00028067); /* jr t0 */
    g_assert_cmphex(le32(vec + 24), ==, (uint32_t)ZSBL_ADDR);
    g_assert_cmphex(le32(vec + 28), ==, (uint32_t)(ZSBL_ADDR >> 32));
    g_assert_cmphex(le32(vec + 32), ==, (uint32_t)FDT_ADDR);
    g_assert_cmphex(le32(vec + 36), ==, (uint32_t)(FDT_ADDR >> 32));

    qtest_quit(qts);
}

static void test_fdt(void)
{
    QTestState *qts = machine_qtest_init();
    uint8_t hdr[40];
    uint8_t *fdt;
    uint32_t totalsize;

    qtest_memread(qts, FDT_ADDR, hdr, sizeof(hdr));
    g_assert_cmphex(be32(hdr), ==, FDT_MAGIC);
    totalsize = be32(hdr + 4);
    g_assert_cmpuint(totalsize, >, sizeof(hdr));
    g_assert_cmpuint(totalsize, <=, MiB);
    g_assert_cmphex(be32(hdr + 20), ==, 17); /* FDT version */

    fdt = g_malloc(totalsize);
    qtest_memread(qts, FDT_ADDR, fdt, totalsize);

    /* Root and memory */
    fdt_check_string(fdt, "/", "compatible", "linkedsemi,linkedsemi_c");
    fdt_check_cells(fdt, "/", "#address-cells",
                    (uint32_t[]){ 2 }, 1);
    fdt_check_string(fdt, "/memory@c0000000", "device_type", "memory");
    fdt_check_cells(fdt, "/memory@c0000000", "reg",
                    (uint32_t[]){ 0, (uint32_t)DRAM_BASE,
                                  0, (uint32_t)DRAM_SIZE }, 4);

    /* CPUs and the machine timebase */
    fdt_check_string(fdt, "/cpus/cpu@0", "device_type", "cpu");
    fdt_check_cells(fdt, "/cpus", "timebase-frequency",
                    (uint32_t[]){ TIMEBASE_FREQ }, 1);

    /* Interrupt controllers */
    fdt_check_string(fdt, "/soc/interrupt-controller@4000000000",
                     "compatible", "thead,c900-plic");
    fdt_check_cells(fdt, "/soc/interrupt-controller@4000000000",
                    "riscv,ndev", (uint32_t[]){ 240 }, 1);
    fdt_check_string(fdt, "/soc/clint@4004000000",
                     "compatible", "thead,c900-clint");

    /* Console */
    fdt_check_string(fdt, "/soc/serial@9600e000",
                     "compatible", "snps,dw-apb-uart");
    fdt_check_cells(fdt, "/soc/serial@9600e000", "interrupts",
                    (uint32_t[]){ UART_IRQ, 4 }, 2);
    fdt_check_string(fdt, "/chosen", "stdout-path",
                     "/soc/serial@9600e000");

    /* Both DWMAC instances and their aliases */
    fdt_check_string_array_first(fdt, "/soc/ethernet@95000000",
                                 "compatible", "snps,dwmac");
    fdt_check_string(fdt, "/soc/ethernet@95000000", "phy-mode", "rgmii");
    fdt_check_cells(fdt, "/soc/ethernet@95000000", "interrupts",
                    (uint32_t[]){ 101, 4 }, 2);
    fdt_check_string_array_first(fdt, "/soc/ethernet@65000000",
                                 "compatible", "snps,dwmac");
    fdt_check_string(fdt, "/soc/ethernet@65000000", "phy-mode", "sgmii");
    fdt_check_cells(fdt, "/soc/ethernet@65000000", "interrupts",
                    (uint32_t[]){ 13, 4 }, 2);
    fdt_check_string(fdt, "/aliases", "rgmii0",
                     "/soc/ethernet@95000000");
    fdt_check_string(fdt, "/aliases", "sgmii0",
                     "/soc/ethernet@65000000");

    /* eMMC */
    fdt_check_string_array_first(fdt, "/soc/mmc@92000000",
                                 "compatible", "snps,dwcmshc-sdhci");
    fdt_check_cells(fdt, "/soc/mmc@92000000", "interrupts",
                    (uint32_t[]){ 60, 4 }, 2);

    /* GPIO controller: ext0/ext1 on 140/139, 254 pads */
    fdt_check_string(fdt, "/soc/gpio@a0003000", "compatible",
                     "linkedsemi,ls2010-gpio");
    fdt_check_cells(fdt, "/soc/gpio@a0003000", "interrupts",
                    (uint32_t[]){ 140, 4, 139, 4 }, 4);
    fdt_check_cells(fdt, "/soc/gpio@a0003000", "ngpios",
                    (uint32_t[]){ 254 }, 1);

    /* Three ADC controllers */
    static const struct {
        const char *path;
        uint32_t irq;
    } adcs[] = {
        { "/soc/adc@6050b000", 141 },
        { "/soc/adc@6050c000", 168 },
        { "/soc/adc@6050d000", 182 },
    };
    for (int i = 0; i < ARRAY_SIZE(adcs); i++) {
        fdt_check_string(fdt, adcs[i].path, "compatible",
                         "linkedsemi,ls2010-adc12b");
        fdt_check_cells(fdt, adcs[i].path, "interrupts",
                        (uint32_t[]){ adcs[i].irq, 4 }, 2);
        fdt_check_cells(fdt, adcs[i].path, "#io-channel-cells",
                        (uint32_t[]){ 1 }, 1);
        fdt_check_cells(fdt, adcs[i].path, "linkedsemi,adc-clk-div",
                        (uint32_t[]){ 36 }, 1);
    }

    /* Two JTAG master controllers and the clock they request */
    static const struct {
        const char *path;
        uint32_t irq;
    } jtagms[] = {
        { "/soc/jtagm@130c000", 132 },
        { "/soc/jtagm@42104000", 131 },
    };
    for (int i = 0; i < ARRAY_SIZE(jtagms); i++) {
        fdt_check_string_array_first(fdt, jtagms[i].path, "compatible",
                                     "linkedsemi,ls-jtag-master");
        fdt_check_cells(fdt, jtagms[i].path, "interrupts",
                        (uint32_t[]){ jtagms[i].irq, 4 }, 2);
        fdt_check_string(fdt, jtagms[i].path, "clock-names",
                         "jtag-master-clk");
    }
    fdt_check_string(fdt, "/fixed-clock-jtagm", "compatible", "fixed-clock");
    fdt_check_cells(fdt, "/fixed-clock-jtagm", "clock-frequency",
                    (uint32_t[]){ 37037000 }, 1);

    /* All 16 I2C controllers, as described by ls2010-common.dtsi */
    static const struct {
        const char *path;
        uint32_t irq;
    } i2cs[] = {
        { "/soc/i2c@96002000", 83 },
        { "/soc/i2c@96003000", 82 },
        { "/soc/i2c@96004000", 81 },
        { "/soc/i2c@96005000", 80 },
        { "/soc/i2c@96006000", 79 },
        { "/soc/i2c@96007000", 78 },
        { "/soc/i2c@96008000", 77 },
        { "/soc/i2c@96009000", 76 },
        { "/soc/i2c@9600a000", 75 },
        { "/soc/i2c@9600b000", 74 },
        { "/soc/i2c@9600c000", 73 },
        { "/soc/i2c@9600d000", 72 },
        { "/soc/i2c@42008000", 41 },
        { "/soc/i2c@42009000", 40 },
        { "/soc/i2c@4200a000", 39 },
        { "/soc/i2c@4200b000", 38 },
    };
    for (int i = 0; i < ARRAY_SIZE(i2cs); i++) {
        g_autofree char *alias = g_strdup_printf("i2c%d", i);

        fdt_check_string(fdt, i2cs[i].path, "compatible",
                         "linkedsemi,ls-i2c");
        fdt_check_cells(fdt, i2cs[i].path, "interrupts",
                        (uint32_t[]){ i2cs[i].irq, 4 }, 2);
        fdt_check_string(fdt, "/aliases", alias, i2cs[i].path);
    }

    /* All 16 I3C controllers, as described by ls2010-common.dtsi */
    static const struct {
        const char *path;
        uint32_t irq;
    } i3cs[] = {
        { "/soc/i3c@1304000", 37 },
        { "/soc/i3c@1305000", 36 },
        { "/soc/i3c@1306000", 35 },
        { "/soc/i3c@1307000", 34 },
        { "/soc/i3c@1308000", 33 },
        { "/soc/i3c@1309000", 32 },
        { "/soc/i3c@130a000", 31 },
        { "/soc/i3c@130b000", 30 },
        { "/soc/i3c@42000000", 29 },
        { "/soc/i3c@42001000", 28 },
        { "/soc/i3c@42002000", 27 },
        { "/soc/i3c@42003000", 26 },
        { "/soc/i3c@42004000", 25 },
        { "/soc/i3c@42005000", 24 },
        { "/soc/i3c@42006000", 23 },
        { "/soc/i3c@42007000", 22 },
    };
    for (int i = 0; i < ARRAY_SIZE(i3cs); i++) {
        g_autofree char *alias = g_strdup_printf("i3c%d", i);

        fdt_check_string(fdt, i3cs[i].path, "compatible", "linkedsemi,i3c");
        fdt_check_cells(fdt, i3cs[i].path, "interrupts",
                        (uint32_t[]){ i3cs[i].irq, 4 }, 2);
        fdt_check_string(fdt, "/aliases", alias, i3cs[i].path);
    }

    /* DWC SSI controllers: fwqspi with the boot flash, spi0..spi2 */
    static const struct {
        const char *path;
        const char *compatible;
        uint32_t irq;
        uint32_t num_cs;
    } spis[] = {
        { "/soc/spi@61000000", "linkedsemi,dwc-ssi-1.01a", 44, 3 },
        { "/soc/spi@62000000", "linkedsemi,dw-apb-ssi",     5, 3 },
        { "/soc/spi@63000000", "linkedsemi,dw-apb-ssi",     4, 3 },
        { "/soc/spi@64000000", "linkedsemi,dw-apb-ssi",     3, 2 },
    };
    for (int i = 0; i < ARRAY_SIZE(spis); i++) {
        fdt_check_string_array_first(fdt, spis[i].path, "compatible",
                                     spis[i].compatible);
        fdt_check_cells(fdt, spis[i].path, "interrupts",
                        (uint32_t[]){ spis[i].irq, 4 }, 2);
        fdt_check_cells(fdt, spis[i].path, "num-cs",
                        (uint32_t[]){ spis[i].num_cs }, 1);
    }
    fdt_check_string(fdt, "/soc/spi@61000000/flash@0",
                     "compatible", "jedec,spi-nor");
    fdt_check_string(fdt, "/soc/spi@62000000/spidev@0",
                     "compatible", "rohm,dh2228fv");

    g_free(fdt);
    qtest_quit(qts);
}

static void test_uart_irq(void)
{
    QTestState *qts = machine_qtest_init();
    uint32_t bit = BIT(UART_IRQ % 32);

    /* DW_apb_uart reset state: transmitter empty, no interrupt */
    g_assert_cmphex(qtest_readl(qts, UART_BASE + UART_IIR), ==,
                    UART_IIR_NO_INT);
    g_assert_cmphex(qtest_readl(qts, UART_BASE + UART_LSR), ==,
                    UART_LSR_THRE | UART_LSR_TEMT);
    g_assert_cmphex(qtest_readl(qts, UART_BASE + UART_USR), ==,
                    UART_USR_TFNF | UART_USR_TFE);
    g_assert_cmphex(plic_pending_word(qts, UART_IRQ) & bit, ==, 0);

    /* Enabling THR-empty raises the level IRQ on PLIC source 71 */
    qtest_writel(qts, UART_BASE + UART_IER, UART_IER_ETBEI);
    g_assert_cmphex(plic_pending_word(qts, UART_IRQ) & bit, ==, bit);

    /* ... and reading IIR acknowledges it, dropping the PLIC line */
    g_assert_cmphex(qtest_readl(qts, UART_BASE + UART_IIR) & 0xf, ==,
                    UART_IIR_THR_EMPTY);
    g_assert_cmphex(plic_pending_word(qts, UART_IRQ) & bit, ==, 0);

    qtest_quit(qts);
}

static void test_plic_clint(void)
{
    QTestState *qts = machine_qtest_init();
    uint64_t t0, t1;

    /* Three priority bits: 0..7 are legal, and the value reads back */
    qtest_writel(qts, PLIC_BASE + 4 * UART_IRQ, 7);
    g_assert_cmphex(qtest_readl(qts, PLIC_BASE + 4 * UART_IRQ), ==, 7);

    /* mtimecmp is a full 64-bit register */
    qtest_writeq(qts, CLINT_BASE + CLINT_MTIMECMP_OFF,
                 0x0123456789abcdefULL);
    g_assert_cmphex(qtest_readq(qts, CLINT_BASE + CLINT_MTIMECMP_OFF), ==,
                    0x0123456789abcdefULL);

    /* mtime advances at the machine timebase frequency */
    t0 = qtest_readq(qts, CLINT_BASE + CLINT_MTIME_OFF);
    qtest_clock_step(qts, NANOSECONDS_PER_SECOND);
    t1 = qtest_readq(qts, CLINT_BASE + CLINT_MTIME_OFF);
    g_assert_cmphex(t1 - t0, ==, TIMEBASE_FREQ);

    qtest_quit(qts);
}

/*
 * Every I2C controller from ls2010-common.dtsi must be mapped.  CR1.PE is
 * writable, so write it and read it back: an unmapped window reads as zero.
 */
static void test_i2c_windows(void)
{
    static const uint64_t bases[] = {
        0x96002000ULL, 0x96003000ULL, 0x96004000ULL, 0x96005000ULL,
        0x96006000ULL, 0x96007000ULL, 0x96008000ULL, 0x96009000ULL,
        0x9600a000ULL, 0x9600b000ULL, 0x9600c000ULL, 0x9600d000ULL,
        0x42008000ULL, 0x42009000ULL, 0x4200a000ULL, 0x4200b000ULL,
    };
    QTestState *qts = machine_qtest_init();

    for (int i = 0; i < ARRAY_SIZE(bases); i++) {
        qtest_writel(qts, bases[i], 1); /* CR1.PE */
        g_assert_cmphex(qtest_readl(qts, bases[i]), ==, 1);
        qtest_writel(qts, bases[i], 0);
    }

    qtest_quit(qts);
}

/*
 * Every I3C controller from ls2010-common.dtsi must be mapped.  R_CCCMASK
 * (0x10c) is read/write, so write it and read it back: an unmapped window
 * reads as zero.
 */
static void test_i3c_windows(void)
{
    static const uint64_t bases[] = {
        0x1304000ULL, 0x1305000ULL, 0x1306000ULL, 0x1307000ULL,
        0x1308000ULL, 0x1309000ULL, 0x130a000ULL, 0x130b000ULL,
        0x42000000ULL, 0x42001000ULL, 0x42002000ULL, 0x42003000ULL,
        0x42004000ULL, 0x42005000ULL, 0x42006000ULL, 0x42007000ULL,
    };
    enum { R_CCCMASK = 0x10c };
    QTestState *qts = machine_qtest_init();

    for (int i = 0; i < ARRAY_SIZE(bases); i++) {
        qtest_writel(qts, bases[i] + R_CCCMASK, 0x5a);
        g_assert_cmphex(qtest_readl(qts, bases[i] + R_CCCMASK), ==, 0x5a);
        qtest_writel(qts, bases[i] + R_CCCMASK, 0x7f);
    }

    qtest_quit(qts);
}

/*
 * Every DWC SSI controller from ls2010-common.dtsi must be mapped.  The
 * version register (0x5c) reads a fixed non-zero value on every instance,
 * while an unmapped window reads as zero.
 */
static void test_spi_windows(void)
{
    static const uint64_t bases[] = {
        0x61000000ULL, 0x62000000ULL, 0x63000000ULL, 0x64000000ULL,
    };
    enum { R_SSIC_VERSION_ID = 0x5c, DWC_SSI_VERSION = 0x3130332a };
    QTestState *qts = machine_qtest_init();

    for (int i = 0; i < ARRAY_SIZE(bases); i++) {
        g_assert_cmphex(qtest_readl(qts, bases[i] + R_SSIC_VERSION_ID), ==,
                        DWC_SSI_VERSION);
    }

    qtest_quit(qts);
}

/*
 * The "simulation2" sifive-test device is how a guest asks QEMU to exit;
 * FINISHER_PASS must request a clean shutdown.
 */
static void test_sifive_test_exit(void)
{
    QTestState *qts = machine_qtest_init();

    qtest_writel(qts, TEST_BASE, FINISHER_PASS);
    qtest_qmp_eventwait(qts, "SHUTDOWN");
    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-machine/memmap", test_memmap);
    qtest_add_func("/riscv/linkedsemi-machine/reset-vector",
                   test_reset_vector);
    qtest_add_func("/riscv/linkedsemi-machine/fdt", test_fdt);
    qtest_add_func("/riscv/linkedsemi-machine/uart-irq", test_uart_irq);
    qtest_add_func("/riscv/linkedsemi-machine/i2c-windows", test_i2c_windows);
    qtest_add_func("/riscv/linkedsemi-machine/i3c-windows", test_i3c_windows);
    qtest_add_func("/riscv/linkedsemi-machine/spi-windows", test_spi_windows);
    qtest_add_func("/riscv/linkedsemi-machine/plic-clint", test_plic_clint);
    qtest_add_func("/riscv/linkedsemi-machine/sifive-test-exit",
                   test_sifive_test_exit);

    return g_test_run();
}

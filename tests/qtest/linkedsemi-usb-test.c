/*
 * QTests for the CMU910PIX USB host controllers (linkedsemi_c machine).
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
#include "qemu/units.h"
#include "libqtest.h"

/*
 * The machine instantiates the four DWC_usb3 cores as generic xHCI devices.
 * Addresses and PLIC lines mirror hw/riscv/linkedsemi_c.c, the memory map of
 * CMU910PIX UM V0.6 (3.1, p.41) and the interrupt table (p.33); u2_ports /
 * u3_ports are the xHCI p2/p3 properties the machine configures.
 */
struct usb_ctrl {
    uint64_t base;
    unsigned int u2_ports;
    unsigned int u3_ports;
    int plic_irq;
    unsigned int window;
};

static const struct usb_ctrl usb_ctrls[] = {
    /* usb300 / usb301: UM 3.35, one U2 port plus one SuperSpeed port */
    { 0x0000000094000000ULL, 2, 1, 65, 1 * MiB },
    { 0x0000000094100000ULL, 2, 1, 64, 1 * MiB },
    /* usb200 / usb201: UM 3.34, USB 2.0-only (no SuperSpeed port) */
    { 0x0000000094200000ULL, 2, 0, 67, 512 * KiB },
    { 0x0000000094280000ULL, 2, 0, 66, 512 * KiB },
};

#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)

/*
 * xHCI register offsets.  QEMU's model keeps the capability registers in the
 * low 64 bytes, the operational registers at CAPLENGTH (0x40) and the port
 * status/control registers at 0x440 + 0x10 * (port - 1).
 */
#define R_CAPLENGTH         0x000
#define R_HCSPARAMS1        0x004
#define R_HCSPARAMS2        0x008
#define R_HCCPARAMS1        0x010
#define R_DBOFF             0x014
#define R_RTSOFF            0x018
#define R_PROTOCOL_USB2     0x028   /* Supported Protocol: USB 2.0 ports */
#define R_PROTOCOL_USB3     0x038   /* Supported Protocol: USB 3.0 ports */
#define R_USBCMD            0x040
#define R_USBSTS            0x044
#define R_PAGESIZE          0x048
#define R_CONFIG            0x078
#define R_PORTSC(n)         (0x440 + 0x10 * ((n) - 1))

/* Bit definitions (xHCI 1.1, same encoding as hw/usb/hcd-xhci.c) */
#define USBCMD_RS           BIT(0)
#define USBSTS_HCH          BIT(0)
#define PORTSC_CCS          BIT(0)
#define PORTSC_PP           BIT(9)

/*
 * Modelled constants.  UM 3.34 / 3.35 report 64 device slots and one
 * interrupter; the port counts differ from the datasheet on purpose (see
 * linkedsemi_c_usb_create()).
 */
#define USB_NUM_SLOTS       64
#define USB_NUM_INTRS       1
#define CAPLENGTH_VALUE     0x40
#define HCIVERSION_VALUE    0x0100
#define DBOFF_VALUE         0x2000
#define RTSOFF_VALUE        0x1000
#define HCCPARAMS1_VALUE    0x00087001  /* 64-bit DMA, 8 primary streams */

/* The model decodes the low 16 KiB of each AXI window. */
#define USB_XHCI_REG_SIZE   0x4000

static QTestState *usb_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

static uint32_t usb_read(QTestState *qts, uint64_t base, unsigned int offset)
{
    return qtest_readl(qts, base + offset);
}

static void usb_write(QTestState *qts, uint64_t base, unsigned int offset,
                      uint32_t value)
{
    qtest_writel(qts, base + offset, value);
}

static unsigned int ctrl_ports(const struct usb_ctrl *c)
{
    return c->u2_ports + c->u3_ports;
}

static uint32_t ctrl_hcsparams1(const struct usb_ctrl *c)
{
    return (ctrl_ports(c) << 24) | (USB_NUM_INTRS << 8) | USB_NUM_SLOTS;
}

static uint32_t plic_pending(QTestState *qts, int irq)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32));
}


/*
 * Capability registers of all four controllers.
 *
 * HCSPARAMS1 encodes the three numbers the machine configures, so this also
 * guards the 'slots' property: xhci-sysbus leaves numslots at 0 after
 * instance_init and usb_xhci_init() clamps it to 1, a controller that could
 * host a single USB device only.  The two Supported Protocol entries describe
 * the port layout: USB 2.0 ports first, then the SuperSpeed ones.
 */
static void test_capability_registers(void)
{
    QTestState *qts = usb_qtest_init();
    size_t i;

    for (i = 0; i < ARRAY_SIZE(usb_ctrls); i++) {
        const struct usb_ctrl *c = &usb_ctrls[i];
        uint32_t cap = usb_read(qts, c->base, R_CAPLENGTH);

        g_assert_cmphex(cap & 0xff, ==, CAPLENGTH_VALUE);
        g_assert_cmphex(cap >> 16, ==, HCIVERSION_VALUE);

        g_assert_cmphex(usb_read(qts, c->base, R_HCSPARAMS1), ==,
                        ctrl_hcsparams1(c));
        g_assert_cmphex(usb_read(qts, c->base, R_HCSPARAMS2), ==, 0x0000000f);
        g_assert_cmphex(usb_read(qts, c->base, R_HCCPARAMS1), ==,
                        HCCPARAMS1_VALUE);
        g_assert_cmphex(usb_read(qts, c->base, R_DBOFF), ==, DBOFF_VALUE);
        g_assert_cmphex(usb_read(qts, c->base, R_RTSOFF), ==, RTSOFF_VALUE);

        /* USB 2.0 protocol: ports 1 .. u2_ports */
        g_assert_cmphex(usb_read(qts, c->base, R_PROTOCOL_USB2), ==,
                        (c->u2_ports << 8) | 1);
        /* USB 3.0 protocol: u3_ports ports starting right after them */
        g_assert_cmphex(usb_read(qts, c->base, R_PROTOCOL_USB3), ==,
                        (c->u3_ports << 8) | (c->u2_ports + 1));

        /* CONFIG resets with no slots enabled */
        g_assert_cmphex(usb_read(qts, c->base, R_CONFIG), ==, 0);
    }

    qtest_quit(qts);
}

/* The capability registers are read-only; writes must be dropped. */
static void test_capability_regs_read_only(void)
{
    QTestState *qts = usb_qtest_init();
    size_t i;

    for (i = 0; i < ARRAY_SIZE(usb_ctrls); i++) {
        const struct usb_ctrl *c = &usb_ctrls[i];

        usb_write(qts, c->base, R_CAPLENGTH, 0xffffffff);
        usb_write(qts, c->base, R_HCSPARAMS1, 0xffffffff);
        usb_write(qts, c->base, R_HCCPARAMS1, 0xffffffff);
        usb_write(qts, c->base, R_DBOFF, 0xffffffff);
        usb_write(qts, c->base, R_RTSOFF, 0xffffffff);

        g_assert_cmphex(usb_read(qts, c->base, R_CAPLENGTH) & 0xff, ==,
                        CAPLENGTH_VALUE);
        g_assert_cmphex(usb_read(qts, c->base, R_HCSPARAMS1), ==,
                        ctrl_hcsparams1(c));
        g_assert_cmphex(usb_read(qts, c->base, R_HCCPARAMS1), ==,
                        HCCPARAMS1_VALUE);
        g_assert_cmphex(usb_read(qts, c->base, R_DBOFF), ==, DBOFF_VALUE);
        g_assert_cmphex(usb_read(qts, c->base, R_RTSOFF), ==, RTSOFF_VALUE);
    }

    qtest_quit(qts);
}

/* Root hub ports reset powered but disconnected, on both port types. */
static void test_ports_reset_state(void)
{
    QTestState *qts = usb_qtest_init();
    size_t i;
    unsigned int p;

    for (i = 0; i < ARRAY_SIZE(usb_ctrls); i++) {
        const struct usb_ctrl *c = &usb_ctrls[i];

        for (p = 1; p <= ctrl_ports(c); p++) {
            uint32_t portsc = usb_read(qts, c->base, R_PORTSC(p));

            g_assert_cmphex(portsc & PORTSC_PP, ==, PORTSC_PP);
            g_assert_cmphex(portsc & PORTSC_CCS, ==, 0);
        }
    }

    qtest_quit(qts);
}

/* All controllers are halted after reset and can be started and stopped. */
static void test_run_stop(void)
{
    QTestState *qts = usb_qtest_init();
    size_t i;

    for (i = 0; i < ARRAY_SIZE(usb_ctrls); i++) {
        const struct usb_ctrl *c = &usb_ctrls[i];

        g_assert_cmphex(usb_read(qts, c->base, R_USBCMD), ==, 0);
        g_assert_cmphex(usb_read(qts, c->base, R_USBSTS) & USBSTS_HCH, ==,
                        USBSTS_HCH);
        g_assert_cmphex(usb_read(qts, c->base, R_PAGESIZE), ==, 1);

        usb_write(qts, c->base, R_USBCMD, USBCMD_RS);
        g_assert_cmphex(usb_read(qts, c->base, R_USBCMD) & USBCMD_RS, ==,
                        USBCMD_RS);
        g_assert_cmphex(usb_read(qts, c->base, R_USBSTS) & USBSTS_HCH, ==, 0);

        usb_write(qts, c->base, R_USBCMD, 0);
        g_assert_cmphex(usb_read(qts, c->base, R_USBCMD) & USBCMD_RS, ==, 0);
        g_assert_cmphex(usb_read(qts, c->base, R_USBSTS) & USBSTS_HCH, ==,
                        USBSTS_HCH);
    }

    qtest_quit(qts);
}

/*
 * Only the low 16 KiB of each AXI window is decoded; the rest is mapped as an
 * unimplemented device by linkedsemi_c_usb_create(), so stray accesses read as
 * zero instead of faulting.  The DWC3 global block at 0xc100 (GSNPSID and
 * friends, UM 3.34/3.35) is deliberately not modelled: the vendor kernel
 * binds these controllers through xhci-plat, not through the DWC3 driver.
 */
static void test_window_fence(void)
{
    QTestState *qts = usb_qtest_init();
    g_autofree char *mtree = qtest_hmp(qts, "info mtree");
    size_t i;

    for (i = 0; i < ARRAY_SIZE(usb_ctrls); i++) {
        const struct usb_ctrl *c = &usb_ctrls[i];
        g_autofree char *name =
            g_strdup_printf("linkedsemi_c.usb@%" PRIx64 "-tail", c->base);
        g_autofree char *range =
            g_strdup_printf("%016" PRIx64 "-%016" PRIx64,
                            c->base + USB_XHCI_REG_SIZE,
                            c->base + c->window - 1);
        const unsigned int tails[] = {
            USB_XHCI_REG_SIZE,          /* first byte past the xHCI block */
            0xc100,                     /* DWC3 global registers (GSNPSID) */
        };
        size_t t;

        /*
         * The fence region is named after the controller and covers the whole
         * window above the xHCI block, so a missing or undersized fence shows
         * up here -- unassigned memory would otherwise read as zero as well.
         */
        g_assert_nonnull(strstr(mtree, name));
        g_assert_nonnull(strstr(mtree, range));

        for (t = 0; t < ARRAY_SIZE(tails); t++) {
            usb_write(qts, c->base, tails[t], 0xdeadbeef);
            g_assert_cmphex(usb_read(qts, c->base, tails[t]), ==, 0);
        }
        /* last word of the window */
        usb_write(qts, c->base, c->window - 4, 0xdeadbeef);
        g_assert_cmphex(usb_read(qts, c->base, c->window - 4), ==, 0);
    }

    qtest_quit(qts);
}

/* Nothing is plugged in, so no controller may raise its PLIC line. */
static void test_no_spurious_irq(void)
{
    QTestState *qts = usb_qtest_init();
    size_t i;

    for (i = 0; i < ARRAY_SIZE(usb_ctrls); i++) {
        int irq = usb_ctrls[i].plic_irq;

        g_assert_cmphex(plic_pending(qts, irq) & BIT(irq % 32), ==, 0);
    }

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-usb/capability-registers",
                   test_capability_registers);
    qtest_add_func("/riscv/linkedsemi-usb/capability-regs-read-only",
                   test_capability_regs_read_only);
    qtest_add_func("/riscv/linkedsemi-usb/ports-reset-state",
                   test_ports_reset_state);
    qtest_add_func("/riscv/linkedsemi-usb/run-stop", test_run_stop);
    qtest_add_func("/riscv/linkedsemi-usb/window-fence", test_window_fence);
    qtest_add_func("/riscv/linkedsemi-usb/no-spurious-irq",
                   test_no_spurious_irq);

    return g_test_run();
}

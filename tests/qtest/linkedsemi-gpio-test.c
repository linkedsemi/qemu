/*
 * QTests for the Linkedsemi GPIO controller.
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
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 */

#include "qemu/osdep.h"
#include "libqtest.h"
#include "qapi/qmp/qdict.h"
#include "qapi/qmp/qlist.h"
#include "qapi/qmp/qobject.h"

/* Addresses mirror hw/riscv/linkedsemi_c.c and the GPIO design document. */
#define GPIO_BASE            0x00000000A0003000ULL
#define PLIC_PENDING_BASE    0x0000004000001000ULL
#define GPIO_EXT0_IRQ        140
#define GPIO_EXT1_IRQ        139

#define R_FUNC1_ABCD_EN      0x020
#define R_FUNC1_JTAGMS_EN    0x040
#define R_FUNC2_ABCD_EN      0x044
#define R_FUNC3_UVWX_EN      0x07C
#define R_GPABCD_O           0x0C8
#define R_GPABCD_OE          0x0EC
#define R_GPABCD_I           0x110
#define R_GPABCD_IE          0x134
#define R_GPABCD_PU          0x1A0
#define R_GPABCD_PD          0x1CC
#define R_GPIJKL_I           0x118
#define R_GPIJKL_IE          0x13C
#define R_GPJKL_ODE          0x184
#define R_GPJKL_O            0x0D0
#define R_GPJKL_OE           0x0F4
#define R_GPIL_PU            0x1A8
#define R_GPJ_PU             0x1AC
#define R_GPK_PU             0x1B0
#define R_GPUVWX_O           0x0DC
#define R_GPUVWX_OE          0x100
#define R_GPJTAGMS_O         0x0E8
#define R_GPJTAGMS_OE        0x10C
#define R_GPJTAGMS_I         0x130
#define R_GPJTAGMS_IE        0x154
#define R_GPIO_INTR_SEL      0x2D0
#define R_GPAB_INTR0_MSK     0x2D4
#define R_GPAB_INTR0_CLR     0x31C
#define R_GPAB_INTR0_RAW     0x364
#define R_GPAB_INTR0_STT     0x3AC
#define R_GPAB_INTR1_MSK     0x3F4
#define R_GPAB_INTR1_CLR     0x43C
#define R_GPAB_INTR1_RAW     0x484
#define R_GPAB_INTR1_STT     0x4CC
#define R_GPCD_INTR0_MSK     0x2D8
#define R_GPCD_INTR0_CLR     0x320
#define R_GPCD_INTR0_RAW     0x368
#define R_GPJTAGMS_INTR0_MSK 0x314
#define R_GPJTAGMS_INTR0_CLR 0x35C
#define R_GPJTAGMS_INTR0_RAW 0x3A4
#define R_GPJTAGMS_INTR0_STT 0x3EC
#define R_GPAIO_INTR0_MSK    0x318
#define R_GPAIO_INTR0_CLR    0x360
#define R_GPAIO_INTR0_RAW    0x3A8
#define R_GPAIO_INTR0_STT    0x3F0

/* Global pin indices, matching appendix C and ls_gpio_layouts[]. */
#define PIN_A0               0
#define PIN_B0               8
#define PIN_D0               24
#define PIN_J0               68
#define PIN_K0               76
#define PIN_L0               84
#define PIN_W6               178
#define PIN_FF0              212
#define PIN_JTAGMS0          241
#define PIN_AIO0             246

static uint32_t gpio_readl(QTestState *qts, uint32_t off)
{
    return qtest_readl(qts, GPIO_BASE + off);
}

static void gpio_writel(QTestState *qts, uint32_t off, uint32_t val)
{
    qtest_writel(qts, GPIO_BASE + off, val);
}

static bool plic_pending(QTestState *qts, int irq)
{
    uint32_t word = qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32));

    return word & (1u << (irq % 32));
}

/*
 * The machine creates the GPIO controller with linkedsemi_gpio_create(),
 * so it has no named QOM path and is parked under /machine/unattached.
 */
static char *gpio_controller_path(QTestState *qts)
{
    QDict *resp = qtest_qmp(qts, "{ 'execute': 'qom-list',"
                                 "  'arguments': { 'path': '/machine/unattached' } }");
    QList *list = qobject_to(QList, qdict_get(resp, "return"));
    QListEntry *entry;
    char *path = NULL;

    g_assert_nonnull(list);
    QLIST_FOREACH_ENTRY(list, entry) {
        QDict *child = qobject_to(QDict, qlist_entry_obj(entry));
        const char *type = qdict_get_str(child, "type");

        if (strcmp(type, "child<linkedsemi-gpio>")) {
            continue;
        }
        path = g_strdup_printf("/machine/unattached/%s",
                               qdict_get_str(child, "name"));
        break;
    }
    qobject_unref(resp);
    g_assert_nonnull(path);
    return path;
}

static QTestState *gpio_qtest_init(char **path_out, bool intercept_out)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M "
                                 "-display none -serial none -nodefaults");
    char *path = gpio_controller_path(qts);

    if (intercept_out) {
        qtest_irq_intercept_out_named(qts, path, "gpio-out");
    }
    if (path_out) {
        *path_out = path;
    } else {
        g_free(path);
    }
    return qts;
}

static void test_reset(void)
{
    QTestState *qts = gpio_qtest_init(NULL, false);

    g_assert_cmphex(gpio_readl(qts, R_FUNC3_UVWX_EN), ==, 0x00C00000);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_IE), ==, 0x0000001F);
    g_assert_cmphex(gpio_readl(qts, R_FUNC1_ABCD_EN), ==, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_MSK), ==, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPIO_INTR_SEL), ==, 0);
    g_assert_cmphex(gpio_readl(qts, 0x550), ==, 0);
    g_assert_cmphex(gpio_readl(qts, 0x000), ==, 0);

    qtest_quit(qts);
}

static void test_register_rw(void)
{
    QTestState *qts = gpio_qtest_init(NULL, false);

    gpio_writel(qts, R_FUNC1_ABCD_EN, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, R_FUNC1_ABCD_EN), ==, 0xFFFFFFFF);

    /* gp*_ren is entirely reserved. */
    gpio_writel(qts, 0x158, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, 0x158), ==, 0);

    /* gpabcd_ode is entirely reserved; gpijkl_ode has J/K only. */
    gpio_writel(qts, 0x17C, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, 0x17C), ==, 0);
    gpio_writel(qts, R_GPJKL_ODE, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, R_GPJKL_ODE), ==, 0x00FFFF00);

    /* gpio_intr_sel has only bits 0 and 1. */
    gpio_writel(qts, R_GPIO_INTR_SEL, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, R_GPIO_INTR_SEL), ==, 3);

    /* Input data is RO; writes are ignored. */
    gpio_writel(qts, R_GPABCD_I, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I), ==, 0);

    /* gpeyz_ae valid bits [24:0]. */
    gpio_writel(qts, 0x514, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, 0x514), ==, 0x01FFFFFF);

    qtest_quit(qts);
}

static void test_function_priority_oe(void)
{
    char *path;
    QTestState *qts = gpio_qtest_init(&path, true);

    /* A0 push-pull output: function0 owns the pin. */
    gpio_writel(qts, R_GPABCD_O, 1u << 0);
    gpio_writel(qts, R_GPABCD_OE, 1u << 0);
    g_assert_true(qtest_get_irq(qts, PIN_A0));

    /* function1 wins over function2 and steals the pin from GPIO. */
    gpio_writel(qts, R_FUNC1_ABCD_EN, 1u << 0);
    g_assert_false(qtest_get_irq(qts, PIN_A0));
    gpio_writel(qts, R_FUNC2_ABCD_EN, 1u << 0);
    g_assert_false(qtest_get_irq(qts, PIN_A0));

    /* Only function2 left: still not GPIO. */
    gpio_writel(qts, R_FUNC1_ABCD_EN, 0);
    g_assert_false(qtest_get_irq(qts, PIN_A0));

    /* No alternate function: GPIO owns again. */
    gpio_writel(qts, R_FUNC2_ABCD_EN, 0);
    g_assert_true(qtest_get_irq(qts, PIN_A0));

    /* JTAGMS0 defaults to CPU JTAG, not GPIO. */
    gpio_writel(qts, R_GPJTAGMS_O, 1u << 0);
    gpio_writel(qts, R_GPJTAGMS_OE, 1u << 0);
    g_assert_false(qtest_get_irq(qts, PIN_JTAGMS0));
    gpio_writel(qts, R_FUNC1_JTAGMS_EN, 1u << 0);
    g_assert_true(qtest_get_irq(qts, PIN_JTAGMS0));

    /* W6/W7 default to function3 (cpu0_scl/sda), so GPIO does not own W6. */
    gpio_writel(qts, R_GPUVWX_O, 1u << 22);
    gpio_writel(qts, R_GPUVWX_OE, 1u << 22);
    g_assert_false(qtest_get_irq(qts, PIN_W6));
    /*
     * Clear func3_iow_en[6] (register bit 22) while preserving the rest of
     * the reset value 0x00C00000.  That leaves W7 on function3.
     */
    gpio_writel(qts, R_FUNC3_UVWX_EN, 0x00C00000 & ~(1u << 22));
    g_assert_true(qtest_get_irq(qts, PIN_W6));

    g_free(path);
    qtest_quit(qts);
}

static void test_output_value(void)
{
    char *path;
    QTestState *qts = gpio_qtest_init(&path, true);

    /* A0 push-pull high / low. */
    gpio_writel(qts, R_GPABCD_O, 1u << 0);
    gpio_writel(qts, R_GPABCD_OE, 1u << 0);
    g_assert_true(qtest_get_irq(qts, PIN_A0));

    gpio_writel(qts, R_GPABCD_O, 0);
    g_assert_false(qtest_get_irq(qts, PIN_A0));

    /* OE=0 means no drive. */
    gpio_writel(qts, R_GPABCD_O, 1u << 0);
    gpio_writel(qts, R_GPABCD_OE, 0);
    g_assert_false(qtest_get_irq(qts, PIN_A0));

    /* Alternate function selected: GPIO output is Hi-Z. */
    gpio_writel(qts, R_GPABCD_OE, 1u << 0);
    gpio_writel(qts, R_FUNC1_ABCD_EN, 1u << 0);
    g_assert_false(qtest_get_irq(qts, PIN_A0));

    /* J0 open-drain high is Hi-Z, so gpio-out stays low. */
    gpio_writel(qts, R_GPJKL_ODE, 1u << 8);
    gpio_writel(qts, R_GPJKL_O, 1u << 8);
    gpio_writel(qts, R_GPJKL_OE, 1u << 8);
    g_assert_false(qtest_get_irq(qts, PIN_J0));

    /* J0 open-drain low also drives 0. */
    gpio_writel(qts, R_GPJKL_O, 0);
    g_assert_false(qtest_get_irq(qts, PIN_J0));

    g_free(path);
    qtest_quit(qts);
}

static void test_input_ie_pull(void)
{
    char *path;
    QTestState *qts = gpio_qtest_init(&path, false);

    /* External drive high, IE=0: input reads 0. */
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I) & 1, ==, 0);

    /* IE=1: input reads 1. */
    gpio_writel(qts, R_GPABCD_IE, 1u << 0);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I) & 1, ==, 1);

    /* Floating with pull-up: reads 1. */
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, -1);
    gpio_writel(qts, R_GPABCD_PU, 1u << 0);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I) & 1, ==, 1);

    /* Pull-up and pull-down both set: PD wins. */
    gpio_writel(qts, R_GPABCD_PD, 1u << 0);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I) & 1, ==, 0);

    /* External drive low overrides the pull-up. */
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I) & 1, ==, 0);

    /* JTAGMS0 input enable is on out of reset. */
    qtest_set_irq_in(qts, path, "gpio-in", PIN_JTAGMS0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_I) & 1, ==, 1);

    /* AIO0: enable bit 5, then drive high. */
    gpio_writel(qts, R_GPJTAGMS_IE, gpio_readl(qts, R_GPJTAGMS_IE) |
                (1u << 5));
    qtest_set_irq_in(qts, path, "gpio-in", PIN_AIO0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_I) & (1u << 5), ==, 1u << 5);

    /* tsprst_i[13] is not connected to a modeled pad; it reads 0. */
    qtest_set_irq_in(qts, path, "gpio-in", PIN_FF0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_I) & (1u << 13), ==, 0);

    g_free(path);
    qtest_quit(qts);
}

static void test_pull_jk(void)
{
    char *path;
    QTestState *qts = gpio_qtest_init(&path, false);

    /* J0/K0 input, floating. */
    gpio_writel(qts, R_GPIJKL_IE, (1u << 8) | (1u << 16));
    g_assert_cmphex(gpio_readl(qts, R_GPIJKL_I) & (1u << 8), ==, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPIJKL_I) & (1u << 16), ==, 0);

    /* gpj_pu[7:0] = J0-J7; gpk_pu[7:0] = K0-K7. */
    gpio_writel(qts, R_GPJ_PU, 1u << 0);
    gpio_writel(qts, R_GPK_PU, 1u << 0);
    g_assert_cmphex(gpio_readl(qts, R_GPIJKL_I) & (1u << 8), ==, 1u << 8);
    g_assert_cmphex(gpio_readl(qts, R_GPIJKL_I) & (1u << 16), ==, 1u << 16);

    /* Upper bits are reserved: read back 0xff. */
    gpio_writel(qts, R_GPJ_PU, 0xFFFFFFFF);
    gpio_writel(qts, R_GPK_PU, 0xFFFFFFFF);
    g_assert_cmphex(gpio_readl(qts, R_GPJ_PU), ==, 0xFF);
    g_assert_cmphex(gpio_readl(qts, R_GPK_PU), ==, 0xFF);

    g_free(path);
    qtest_quit(qts);
}

static void test_interrupt_edge_mask_clear(void)
{
    char *path;
    QTestState *qts = gpio_qtest_init(&path, false);

    /* A0 input, externally driven low. */
    gpio_writel(qts, R_GPABCD_IE, 1u << 0);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 0);

    /* Isolate intr0; enable rising only. */
    gpio_writel(qts, R_GPAB_INTR1_MSK, 0xFFFFFFFF);
    gpio_writel(qts, R_GPAB_INTR0_MSK, 0x00000100);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 0x00000101);

    /* Rising edge. */
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_RAW) & 0x1, ==, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_STT) & 0x1, ==, 1);
    g_assert_true(plic_pending(qts, GPIO_EXT0_IRQ));

    /* Clear rising status. */
    gpio_writel(qts, R_GPAB_INTR0_CLR, 1u << 0);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_RAW) & 0x1, ==, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_STT) & 0x1, ==, 0);
    g_assert_false(plic_pending(qts, GPIO_EXT0_IRQ));

    /* Enable both edges; falling edge. */
    gpio_writel(qts, R_GPAB_INTR0_MSK, 0);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_RAW) & 0x100, ==, 0x100);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_STT) & 0x100, ==, 0x100);
    g_assert_true(plic_pending(qts, GPIO_EXT0_IRQ));

    /* Clear falling status. */
    gpio_writel(qts, R_GPAB_INTR0_CLR, 1u << 8);

    /* Masked edge sets RAW but not STT; unmasking exposes it. */
    gpio_writel(qts, R_GPAB_INTR0_MSK, 1u << 0);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_RAW) & 0x1, ==, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_STT) & 0x1, ==, 0);
    g_assert_false(plic_pending(qts, GPIO_EXT0_IRQ));

    gpio_writel(qts, R_GPAB_INTR0_MSK, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_STT) & 0x1, ==, 1);
    g_assert_true(plic_pending(qts, GPIO_EXT0_IRQ));

    g_free(path);
    qtest_quit(qts);
}

static void test_interrupt_routing(void)
{
    char *path;
    QTestState *qts = gpio_qtest_init(&path, false);

    gpio_writel(qts, R_GPABCD_IE, 1u << 0);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 0);

    /* intr0 -> ext0, intr1 -> ext1. */
    gpio_writel(qts, R_GPIO_INTR_SEL, 0x2);
    gpio_writel(qts, R_GPAB_INTR0_MSK, 0x00000100);
    gpio_writel(qts, R_GPAB_INTR1_MSK, 0x00000100);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 0x00000101);
    gpio_writel(qts, R_GPAB_INTR1_CLR, 0x00000101);

    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 1);
    g_assert_true(plic_pending(qts, GPIO_EXT0_IRQ));
    g_assert_true(plic_pending(qts, GPIO_EXT1_IRQ));

    gpio_writel(qts, R_GPAB_INTR0_CLR, 1u << 0);
    g_assert_false(plic_pending(qts, GPIO_EXT0_IRQ));
    g_assert_true(plic_pending(qts, GPIO_EXT1_IRQ));

    gpio_writel(qts, R_GPAB_INTR1_CLR, 1u << 0);
    g_assert_false(plic_pending(qts, GPIO_EXT1_IRQ));

    /* Swap: intr0 -> ext1, intr1 -> ext0. */
    gpio_writel(qts, R_GPIO_INTR_SEL, 0x1);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 0x00000101);
    gpio_writel(qts, R_GPAB_INTR1_CLR, 0x00000101);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 0);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 0x00000101);
    gpio_writel(qts, R_GPAB_INTR1_CLR, 0x00000101);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 1);
    g_assert_true(plic_pending(qts, GPIO_EXT1_IRQ));
    g_assert_true(plic_pending(qts, GPIO_EXT0_IRQ));

    /* Both groups to ext1: ext0 must stay low. */
    gpio_writel(qts, R_GPIO_INTR_SEL, 0x3);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 0x00000101);
    gpio_writel(qts, R_GPAB_INTR1_CLR, 0x00000101);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 0);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 0x00000101);
    gpio_writel(qts, R_GPAB_INTR1_CLR, 0x00000101);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_A0, 1);
    g_assert_false(plic_pending(qts, GPIO_EXT0_IRQ));
    g_assert_true(plic_pending(qts, GPIO_EXT1_IRQ));

    g_free(path);
    qtest_quit(qts);
}

static void test_rstind_tsprst_no_irq(void)
{
    QTestState *qts = gpio_qtest_init(NULL, false);

    /* RSTIND occupies gpjtagms_intr*[31:16]; msk stores but raw/stt are 0. */
    gpio_writel(qts, R_GPJTAGMS_INTR0_MSK, 0xFFFF0000);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_INTR0_MSK), ==, 0xFFFF0000);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_INTR0_RAW) & 0xFFFF0000, ==, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_INTR0_STT) & 0xFFFF0000, ==, 0);
    gpio_writel(qts, R_GPJTAGMS_INTR0_CLR, 0xFFFF0000);
    g_assert_cmphex(gpio_readl(qts, R_GPJTAGMS_INTR0_RAW) & 0xFFFF0000, ==, 0);

    /* TSPRST occupies gpaio_intr*[31:16]. */
    gpio_writel(qts, R_GPAIO_INTR0_MSK, 0xFFFF0000);
    g_assert_cmphex(gpio_readl(qts, R_GPAIO_INTR0_MSK), ==, 0xFFFF0000);
    g_assert_cmphex(gpio_readl(qts, R_GPAIO_INTR0_RAW) & 0xFFFF0000, ==, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPAIO_INTR0_STT) & 0xFFFF0000, ==, 0);
    gpio_writel(qts, R_GPAIO_INTR0_CLR, 0xFFFF0000);
    g_assert_cmphex(gpio_readl(qts, R_GPAIO_INTR0_RAW) & 0xFFFF0000, ==, 0);

    qtest_quit(qts);
}

static void test_access_width(void)
{
    QTestState *qts = gpio_qtest_init(NULL, false);
    uint8_t byte = 0xff;
    uint16_t word = 0xffff;

    gpio_writel(qts, R_FUNC1_ABCD_EN, 0x12345678);
    qtest_writeb(qts, GPIO_BASE + R_FUNC1_ABCD_EN, byte);
    g_assert_cmphex(gpio_readl(qts, R_FUNC1_ABCD_EN), ==, 0x12345678);

    qtest_writew(qts, GPIO_BASE + R_FUNC1_ABCD_EN, word);
    g_assert_cmphex(gpio_readl(qts, R_FUNC1_ABCD_EN), ==, 0x12345678);

    g_assert_cmphex(qtest_readb(qts, GPIO_BASE + 0x550), ==, 0);
    g_assert_cmphex(qtest_readl(qts, GPIO_BASE + 0xFFC), ==, 0);

    qtest_quit(qts);
}

/*
 * Pins whose attributes do not share one bit position: B0 has data bit 8
 * but interrupt bit 16, D0 has data bit 24 but interrupt bit 16 in GPCD,
 * and L0 has data bit 24 but pull bit 8.
 */
static void test_pin_layout(void)
{
    char *path;
    QTestState *qts = gpio_qtest_init(&path, false);

    /* B0: data bit 8, interrupt bit 16. */
    gpio_writel(qts, R_GPAB_INTR0_MSK, 0);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 0xFFFFFFFF);
    gpio_writel(qts, R_GPABCD_IE, 1u << 8);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_B0, 0);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_B0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I) & (1u << 8), ==, 1u << 8);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_RAW) & (1u << 16),
                    ==, 1u << 16);
    gpio_writel(qts, R_GPAB_INTR0_CLR, 1u << 16);
    g_assert_cmphex(gpio_readl(qts, R_GPAB_INTR0_RAW) & (1u << 16), ==, 0);

    /* D0: data bit 24, interrupt bit 16 in GPCD. */
    gpio_writel(qts, R_GPCD_INTR0_MSK, 0);
    gpio_writel(qts, R_GPCD_INTR0_CLR, 0xFFFFFFFF);
    gpio_writel(qts, R_GPABCD_IE, 1u << 24);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_D0, 0);
    qtest_set_irq_in(qts, path, "gpio-in", PIN_D0, 1);
    g_assert_cmphex(gpio_readl(qts, R_GPABCD_I) & (1u << 24), ==, 1u << 24);
    g_assert_cmphex(gpio_readl(qts, R_GPCD_INTR0_RAW) & (1u << 16),
                    ==, 1u << 16);
    gpio_writel(qts, R_GPCD_INTR0_CLR, 1u << 16);
    g_assert_cmphex(gpio_readl(qts, R_GPCD_INTR0_RAW) & (1u << 16), ==, 0);

    /* L0: data bit 24, pull bit 8. */
    gpio_writel(qts, R_GPIJKL_IE, 1u << 24);
    gpio_writel(qts, R_GPIL_PU, 1u << 8);
    g_assert_cmphex(gpio_readl(qts, R_GPIJKL_I) & (1u << 24), ==, 1u << 24);
    gpio_writel(qts, R_GPIL_PU, 0);
    g_assert_cmphex(gpio_readl(qts, R_GPIJKL_I) & (1u << 24), ==, 0);

    g_free(path);
    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/linkedsemi-gpio/reset", test_reset);
    qtest_add_func("/linkedsemi-gpio/register-rw", test_register_rw);
    qtest_add_func("/linkedsemi-gpio/function-priority-oe",
                   test_function_priority_oe);
    qtest_add_func("/linkedsemi-gpio/output-value", test_output_value);
    qtest_add_func("/linkedsemi-gpio/input-ie-pull", test_input_ie_pull);
    qtest_add_func("/linkedsemi-gpio/pull-jk", test_pull_jk);
    qtest_add_func("/linkedsemi-gpio/pin-layout", test_pin_layout);
    qtest_add_func("/linkedsemi-gpio/interrupt-edge-mask-clear",
                   test_interrupt_edge_mask_clear);
    qtest_add_func("/linkedsemi-gpio/interrupt-routing",
                   test_interrupt_routing);
    qtest_add_func("/linkedsemi-gpio/rstind-tsprst-no-irq",
                   test_rstind_tsprst_no_irq);
    qtest_add_func("/linkedsemi-gpio/access-width", test_access_width);

    return g_test_run();
}

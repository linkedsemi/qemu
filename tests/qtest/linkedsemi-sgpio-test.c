/*
 * QTests for the Linkedsemi_c SGPIO masters (UM V0.6 §3.42, p.4875-4900).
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
#include "qapi/qmp/qdict.h"
#include "qapi/qmp/qlist.h"

/*
 * The two masters live on the linkedsemi_c machine; the addresses below mirror
 * hw/riscv/linkedsemi_c.c and UM V0.6 §3.42.
 */
#define SGPIO_MST0_BASE     0x000000004200C000ULL
#define SGPIO_MST1_BASE     0x000000004200D000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)

/* UM V0.6 p.35, c908 column */
#define SGPIO_MST0_IRQ      7
#define SGPIO_MST1_IRQ      6

/* Per group register block, stride 0x1c (UM V0.6 §3.42.2.1-§3.42.2.56) */
#define SGPIO_GROUP_STRIDE  0x1c
#define SGPIO_DATA(n)          (SGPIO_GROUP_STRIDE * (n) + 0x000)
#define SGPIO_INTR_EN(n)       (SGPIO_GROUP_STRIDE * (n) + 0x004)
#define SGPIO_INTR_TYPE0(n)    (SGPIO_GROUP_STRIDE * (n) + 0x008)
#define SGPIO_INTR_TYPE1(n)    (SGPIO_GROUP_STRIDE * (n) + 0x00c)
#define SGPIO_INTR_TYPE2(n)    (SGPIO_GROUP_STRIDE * (n) + 0x010)
#define SGPIO_STATUS(n)        (SGPIO_GROUP_STRIDE * (n) + 0x014)
#define SGPIO_REST_TOLERANT(n) (SGPIO_GROUP_STRIDE * (n) + 0x018)

/* Shared block (UM V0.6 §3.42.2.57-§3.42.2.73) */
#define SGPIO_CONFG         0x0e0
#define SGPIO_MASK(n)       (0x0e4 + 0x4 * (n))
#define SGPIO_READ_DATA(n)  (0x104 + 0x4 * (n))
#define SGPIO_REG_END       0x124

/* Writable CONFG bits: clock_div | num | op_mode | en */
#define SGPIO_CONFG_WMASK   0xffff07e3u

/* Number of groups one master owns; each group is a 32-lane frame */
#define SGPIO_NR_GROUPS     8

static QTestState *sgpio_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

/*
 * Locate a master by its "device-id" property under /machine/unattached: the
 * machine instantiates both, so the type alone is not enough.
 */
static char *sgpio_find_device(QTestState *qts, int device_id)
{
    QDict *resp = qtest_qmp(qts,
        "{'execute':'qom-list','arguments':{'path':'/machine/unattached'}}");
    QList *children;
    QListEntry *entry;
    char *found = NULL;

    g_assert_nonnull(resp);
    children = qdict_get_qlist(resp, "return");
    g_assert_nonnull(children);

    QLIST_FOREACH_ENTRY(children, entry) {
        QDict *child = qobject_to(QDict, qlist_entry_obj(entry));
        const char *name;
        const char *type;
        g_autofree char *cand = NULL;
        QDict *get;
        int64_t id;

        if (!child) {
            continue;
        }
        name = qdict_get_try_str(child, "name");
        type = qdict_get_try_str(child, "type");
        if (!name || !type || strcmp(type, "child<linkedsemi-sgpio>") != 0) {
            continue;
        }

        cand = g_strdup_printf("/machine/unattached/%s", name);
        get = qtest_qmp(qts,
            "{'execute':'qom-get','arguments':{'path':%s,"
            "'property':'device-id'}}", cand);
        g_assert_nonnull(get);
        id = qdict_get_int(get, "return");
        qobject_unref(get);

        if (id == device_id) {
            found = g_strdup(cand);
            break;
        }
    }

    qobject_unref(resp);
    g_assert_nonnull(found);
    return found;
}

/* Inject one 32-lane input frame, i.e. what a 74LV165 chain would shift in */
static void sgpio_set_input(QTestState *qts, const char *dev, unsigned group,
                            uint32_t value)
{
    g_autofree char *prop = g_strdup_printf("input%u", group);

    qtest_qmp_assert_success(qts,
        "{'execute':'qom-set','arguments':{'path':%s,'property':%s,"
        "'value':%u}}", dev, prop, value);
}

/* Level of one PLIC source in the gateway pending bitmap */
static bool sgpio_plic_pending(QTestState *qts, unsigned irq)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32)) &
           BIT(irq % 32);
}

/*
 * Program bit 0 of group 0 for one trigger code and drive the input frame from
 * @pre to @post; return the resulting STATUS bit 0.
 */
static uint32_t sgpio_run_trigger(QTestState *qts, const char *dev,
                                  uint32_t pre, uint32_t post,
                                  uint32_t type0, uint32_t type1,
                                  uint32_t type2)
{
    const uint64_t base = SGPIO_MST0_BASE;

    qtest_writel(qts, base + SGPIO_INTR_TYPE0(0), type0);
    qtest_writel(qts, base + SGPIO_INTR_TYPE1(0), type1);
    qtest_writel(qts, base + SGPIO_INTR_TYPE2(0), type2);
    qtest_writel(qts, base + SGPIO_INTR_EN(0), 0x1);

    /* settle the old level, then drop whatever that transition raised */
    sgpio_set_input(qts, dev, 0, pre);
    qtest_writel(qts, base + SGPIO_STATUS(0), 0xffffffff);

    sgpio_set_input(qts, dev, 0, post);

    return qtest_readl(qts, base + SGPIO_STATUS(0)) & 0x1;
}

static void test_reset_values(void)
{
    QTestState *qts = sgpio_qtest_init();
    unsigned g;

    for (g = 0; g < SGPIO_NR_GROUPS; g++) {
        g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_DATA(g)),
                        ==, 0);
        g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_INTR_EN(g)),
                        ==, 0);
        g_assert_cmphex(qtest_readl(qts,
                        SGPIO_MST0_BASE + SGPIO_INTR_TYPE0(g)), ==, 0);
        g_assert_cmphex(qtest_readl(qts,
                        SGPIO_MST0_BASE + SGPIO_INTR_TYPE1(g)), ==, 0);
        g_assert_cmphex(qtest_readl(qts,
                        SGPIO_MST0_BASE + SGPIO_INTR_TYPE2(g)), ==, 0);
        g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_STATUS(g)),
                        ==, 0);
        g_assert_cmphex(qtest_readl(qts,
                        SGPIO_MST0_BASE + SGPIO_REST_TOLERANT(g)), ==, 0);
        g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_MASK(g)),
                        ==, 0);
        g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_READ_DATA(g)),
                        ==, 0);
    }
    g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_CONFG), ==, 0);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MST1_BASE + SGPIO_CONFG), ==, 0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MST0_IRQ));
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MST1_IRQ));

    qtest_quit(qts);
}

/* SGPIOx: write the output frame, read the input frame (UM §3.42.2.1) */
static void test_input_frame_read_back(void)
{
    QTestState *qts = sgpio_qtest_init();
    g_autofree char *mst0 = sgpio_find_device(qts, 0);

    qtest_writel(qts, SGPIO_MST0_BASE + SGPIO_DATA(3), 0xdeadbeef);
    /* the same register reads back the input frame, not what was written */
    g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_DATA(3)), ==, 0);

    sgpio_set_input(qts, mst0, 3, 0x1234abcd);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_DATA(3)),
                    ==, 0x1234abcd);

    /* writing the output frame again must not disturb the input frame */
    qtest_writel(qts, SGPIO_MST0_BASE + SGPIO_DATA(3), 0x0);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_DATA(3)),
                    ==, 0x1234abcd);

    qtest_quit(qts);
}

/* READ_DATA returns the output frame that was written (the 74LV595 side) */
static void test_output_read_back(void)
{
    QTestState *qts = sgpio_qtest_init();
    unsigned g;

    for (g = 0; g < SGPIO_NR_GROUPS; g++) {
        uint32_t v = 0x01020304u * (g + 1);

        qtest_writel(qts, SGPIO_MST0_BASE + SGPIO_DATA(g), v);
        g_assert_cmphex(qtest_readl(qts,
                        SGPIO_MST0_BASE + SGPIO_READ_DATA(g)), ==, v);
    }

    qtest_quit(qts);
}

static void test_confg_fields(void)
{
    QTestState *qts = sgpio_qtest_init();
    /* en | push-pull | num = 32 | clock_div = 18, like the vendor driver */
    const uint32_t v = 0x00120403;

    qtest_writel(qts, SGPIO_MST0_BASE + SGPIO_CONFG, v);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_CONFG), ==, v);

    /* disabling the block keeps the other fields */
    qtest_writel(qts, SGPIO_MST0_BASE + SGPIO_CONFG, v & ~1u);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MST0_BASE + SGPIO_CONFG), ==,
                    v & ~1u);

    qtest_quit(qts);
}

/* STATUS is write-one-to-clear, one bit at a time (UM §3.42.2.6) */
static void test_status_w1c(void)
{
    QTestState *qts = sgpio_qtest_init();
    g_autofree char *mst0 = sgpio_find_device(qts, 0);
    const uint64_t base = SGPIO_MST0_BASE;
    const unsigned g = 2;

    /* rising edge on lanes 0 and 3 */
    qtest_writel(qts, base + SGPIO_INTR_TYPE0(g), 0x9);
    qtest_writel(qts, base + SGPIO_INTR_EN(g), 0x9);

    sgpio_set_input(qts, mst0, g, 0x0);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(g)), ==, 0);

    sgpio_set_input(qts, mst0, g, 0x9);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(g)), ==, 0x9);

    /* one clears only the bit it names */
    qtest_writel(qts, base + SGPIO_STATUS(g), 0x1);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(g)), ==, 0x8);

    /*
     * A driver clearing everything at probe time writes all ones, including
     * over bits that are not pending: that must stay harmless.
     */
    qtest_writel(qts, base + SGPIO_STATUS(g), 0xffffffff);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(g)), ==, 0);
    qtest_writel(qts, base + SGPIO_STATUS(5), 0xffffffff);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(5)), ==, 0);

    qtest_quit(qts);
}

/* type2:type1:type0 = 000 falling, 001 rising (UM §3.42.2.3-2.5) */
static void test_trigger_edges(void)
{
    QTestState *qts = sgpio_qtest_init();
    g_autofree char *mst0 = sgpio_find_device(qts, 0);

    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x1, 0x0, 0, 0, 0), ==, 0x1);
    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x0, 0x1, 0, 0, 0), ==, 0x0);
    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x0, 0x1, 1, 0, 0), ==, 0x1);
    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x1, 0x0, 1, 0, 0), ==, 0x0);

    qtest_quit(qts);
}

/* 010 level low, 011 level high */
static void test_trigger_levels(void)
{
    QTestState *qts = sgpio_qtest_init();
    g_autofree char *mst0 = sgpio_find_device(qts, 0);

    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x1, 0x0, 0, 1, 0), ==, 0x1);
    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x0, 0x1, 0, 1, 0), ==, 0x0);
    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x0, 0x1, 1, 1, 0), ==, 0x1);
    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x1, 0x0, 1, 1, 0), ==, 0x0);

    qtest_quit(qts);
}

/* type2 = 1 raises on both edges */
static void test_trigger_dual_edge(void)
{
    QTestState *qts = sgpio_qtest_init();
    g_autofree char *mst0 = sgpio_find_device(qts, 0);

    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x0, 0x1, 0, 0, 1), ==, 0x1);
    g_assert_cmphex(sgpio_run_trigger(qts, mst0, 0x1, 0x0, 0, 0, 1), ==, 0x1);

    qtest_quit(qts);
}

/* A lane only raises STATUS while its INTR_EN bit is set */
static void test_irq_gated_by_enable(void)
{
    QTestState *qts = sgpio_qtest_init();
    g_autofree char *mst0 = sgpio_find_device(qts, 0);
    const uint64_t base = SGPIO_MST0_BASE;

    /* default trigger code is 000 (falling) and INTR_EN is still 0 */
    sgpio_set_input(qts, mst0, 0, 0x1);
    sgpio_set_input(qts, mst0, 0, 0x0);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(0)), ==, 0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MST0_IRQ));

    /* the same transition raises once the lane is enabled */
    qtest_writel(qts, base + SGPIO_INTR_EN(0), 0x1);
    sgpio_set_input(qts, mst0, 0, 0x1);
    sgpio_set_input(qts, mst0, 0, 0x0);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(0)), ==, 0x1);
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MST0_IRQ));

    /* W1C on STATUS clears the bit and drops the line ... */
    qtest_writel(qts, base + SGPIO_STATUS(0), 0x1);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(0)), ==, 0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MST0_IRQ));

    /* ... and the next falling edge raises it again */
    sgpio_set_input(qts, mst0, 0, 0x1);
    sgpio_set_input(qts, mst0, 0, 0x0);
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(0)), ==, 0x1);
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MST0_IRQ));

    /*
     * Writing INTR_EN re-evaluates the line: masking the lane lowers it even
     * though STATUS is still pending, unmasking raises it again.
     */
    qtest_writel(qts, base + SGPIO_INTR_EN(0), 0x0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MST0_IRQ));
    g_assert_cmphex(qtest_readl(qts, base + SGPIO_STATUS(0)), ==, 0x1);

    qtest_writel(qts, base + SGPIO_INTR_EN(0), 0x1);
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MST0_IRQ));

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-sgpio/reset-values",
                   test_reset_values);
    qtest_add_func("/riscv/linkedsemi-sgpio/input-frame-read-back",
                   test_input_frame_read_back);
    qtest_add_func("/riscv/linkedsemi-sgpio/output-read-back",
                   test_output_read_back);
    qtest_add_func("/riscv/linkedsemi-sgpio/confg-fields", test_confg_fields);
    qtest_add_func("/riscv/linkedsemi-sgpio/status-w1c", test_status_w1c);
    qtest_add_func("/riscv/linkedsemi-sgpio/trigger-edges",
                   test_trigger_edges);
    qtest_add_func("/riscv/linkedsemi-sgpio/trigger-levels",
                   test_trigger_levels);
    qtest_add_func("/riscv/linkedsemi-sgpio/trigger-dual-edge",
                   test_trigger_dual_edge);
    qtest_add_func("/riscv/linkedsemi-sgpio/irq-gated-by-enable",
                   test_irq_gated_by_enable);
                   
    return g_test_run();
}

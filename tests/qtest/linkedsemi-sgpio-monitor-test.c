/*
 * QTests for the Linkedsemi_c SGPIO monitors (UM V0.6 §3.43, p.4901-4902).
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
 * Addresses mirror hw/riscv/linkedsemi_c.c; the monitor snoops the master it
 * is paired with (monitor0 <- MST0, monitor1 <- MST1).
 */
#define SGPIO_MST0_BASE     0x000000004200C000ULL
#define SGPIO_MST1_BASE     0x000000004200D000ULL
#define SGPIO_MON0_BASE     0x0000000042128000ULL
#define SGPIO_MON1_BASE     0x000000004212C000ULL
#define PLIC_BASE           0x0000004000000000ULL
#define PLIC_PENDING_BASE   (PLIC_BASE + 0x1000)

/* UM V0.6 p.31 / p.35, c908 column */
#define SGPIO_MON0_IRQ      8
#define SGPIO_MON1_IRQ      174

/* Master: one 32-bit frame word per group (stride 0x1c) */
#define MST_GROUP_STRIDE    0x1c
#define MST_DATA(n)          (MST_GROUP_STRIDE * (n) + 0x000)

/* Monitor registers (UM V0.6 §3.43.2.1-§3.43.2.8) */
#define MON_WORDS            3
#define MON_INITIATOR(n)     (0x000 + 0x4 * (n))
#define MON_TARGET(n)        (0x00c + 0x4 * (n))
#define MON_STATUS           0x018
#define MON_INTR             0x01c
#define MON_REG_END          0x020

/* slave_status fields */
#define STATUS_VALID_FRAME   BIT(0)
#define STATUS_CPHA1         BIT(1)
#define STATUS_CPHA0         BIT(2)
#define STATUS_CPOL          BIT(3)
#define STATUS_EN            BIT(4)
#define STATUS_CAP_DLY       BIT(5)
#define STATUS_ORDER         BIT(6)
#define STATUS_DATA_UPD      BIT(7)
#define STATUS_PATTERN(p)    (((p) & 0xf) << 16)
#define STATUS_WMASK         0x000f00feu
/* cap_dly, cpha0 and cpha1 reset to one (p.4902) */
#define STATUS_RESET         (STATUS_CAP_DLY | STATUS_CPHA0 | STATUS_CPHA1)

/* slave_intr fields */
#define INTR_NEW_FRAME       BIT(0)
#define INTR_INTR_EN         BIT(16)

static QTestState *sgpio_qtest_init(void)
{
    return qtest_init("-M linkedsemi_c -m 256M -display none -serial none");
}

/*
 * The machine creates the devices with qdev_new(), so they have no named QOM
 * path: qdev parks them under /machine/unattached.  Pick the instance by its
 * type and device-id property, like linkedsemi-sgpio-test.c does.
 */
static char *sgpio_find_device(QTestState *qts, const char *type, int device_id)
{
    g_autofree char *want = g_strdup_printf("child<%s>", type);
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
        const char *child_type;
        g_autofree char *cand = NULL;
        QDict *get;
        int64_t id;

        if (!child) {
            continue;
        }
        name = qdict_get_try_str(child, "name");
        child_type = qdict_get_try_str(child, "type");
        if (!name || !child_type || strcmp(child_type, want) != 0) {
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

static bool sgpio_plic_pending(QTestState *qts, unsigned irq)
{
    return qtest_readl(qts, PLIC_PENDING_BASE + 4 * (irq / 32)) &
           BIT(irq % 32);
}

/* Program slave_status: sampling controls plus the SLoad pattern. */
static void mon_config(QTestState *qts, uint64_t base, uint32_t flags,
                       unsigned pattern)
{
    qtest_writel(qts, base + MON_STATUS,
                 STATUS_RESET | flags | STATUS_PATTERN(pattern));
}

/* Write one complete initiator frame (all three 32-bit words). */
static void mst_send_frame(QTestState *qts, uint64_t base, const uint32_t w[3])
{
    unsigned i;

    for (i = 0; i < MON_WORDS; i++) {
        qtest_writel(qts, base + MST_DATA(i), w[i]);
    }
}

static void test_reset_values(void)
{
    QTestState *qts = sgpio_qtest_init();
    unsigned g;

    for (g = 0; g < MON_WORDS; g++) {
        g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INITIATOR(g)),
                        ==, 0);
        g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_TARGET(g)),
                        ==, 0);
    }
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_STATUS),
                    ==, STATUS_RESET);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR), ==, 0);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON1_BASE + MON_STATUS),
                    ==, STATUS_RESET);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON1_BASE + MON_INTR), ==, 0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON1_IRQ));

    qtest_quit(qts);
}

/* A complete frame is latched and raises new_frame. */
static void test_frame_capture(void)
{
    QTestState *qts = sgpio_qtest_init();
    const uint32_t frame[MON_WORDS] = { 0x0a000001, 0x00000002, 0x00000004 };
    unsigned i;

    mon_config(qts, SGPIO_MON0_BASE, STATUS_EN, 0x0);
    qtest_writel(qts, SGPIO_MON0_BASE + MON_INTR, INTR_INTR_EN);
    mst_send_frame(qts, SGPIO_MST0_BASE, frame);

    for (i = 0; i < MON_WORDS; i++) {
        g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INITIATOR(i)),
                        ==, frame[i]);
        /* nothing was injected on the SDataIn side */
        g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_TARGET(i)),
                        ==, 0);
    }
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR) &
                    INTR_NEW_FRAME, ==, INTR_NEW_FRAME);
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    qtest_quit(qts);
}

/* new_frame is write one to clear */
static void test_new_frame_w1c(void)
{
    QTestState *qts = sgpio_qtest_init();
    const uint32_t frame[MON_WORDS] = { 0x1, 0x2, 0x3 };

    mon_config(qts, SGPIO_MON0_BASE, STATUS_EN, 0x0);
    qtest_writel(qts, SGPIO_MON0_BASE + MON_INTR, INTR_INTR_EN);
    mst_send_frame(qts, SGPIO_MST0_BASE, frame);
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    qtest_writel(qts, SGPIO_MON0_BASE + MON_INTR, INTR_NEW_FRAME);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR), ==, 0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    qtest_quit(qts);
}

/* valid_frame compares the frame's first four bits with sload_pattern */
static void test_valid_frame(void)
{
    QTestState *qts = sgpio_qtest_init();
    const uint32_t match[MON_WORDS] = { 0xa, 0x2, 0x3 };
    const uint32_t mismatch[MON_WORDS] = { 0xb, 0x2, 0x3 };

    mon_config(qts, SGPIO_MON0_BASE, STATUS_EN, 0xa);
    mst_send_frame(qts, SGPIO_MST0_BASE, match);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_STATUS) &
                    STATUS_VALID_FRAME, ==, STATUS_VALID_FRAME);

    mst_send_frame(qts, SGPIO_MST0_BASE, mismatch);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_STATUS) &
                    STATUS_VALID_FRAME, ==, 0);

    qtest_quit(qts);
}


/* new_frame latches regardless of intr_en; intr_en only gates the IRQ line */
static void test_irq_gated_by_intr_en(void)
{
    QTestState *qts = sgpio_qtest_init();
    const uint32_t frame[MON_WORDS] = { 0x1, 0x2, 0x3 };

    mon_config(qts, SGPIO_MON0_BASE, STATUS_EN, 0x0);
    mst_send_frame(qts, SGPIO_MST0_BASE, frame);

    /* the status latches without intr_en, the line stays low */
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR) &
                    INTR_NEW_FRAME, ==, INTR_NEW_FRAME);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    /* enabling the interrupt raises the line for the pending frame */
    qtest_writel(qts, SGPIO_MON0_BASE + MON_INTR, INTR_INTR_EN);
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    /* masking the interrupt drops the line, the status stays pending */
    qtest_writel(qts, SGPIO_MON0_BASE + MON_INTR, 0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR) &
                    INTR_NEW_FRAME, ==, INTR_NEW_FRAME);

    /* unmasking re-raises it because the status is sticky */
    qtest_writel(qts, SGPIO_MON0_BASE + MON_INTR, INTR_INTR_EN);
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    /* acknowledge with the enable kept */
    qtest_writel(qts, SGPIO_MON0_BASE + MON_INTR,
                 INTR_INTR_EN | INTR_NEW_FRAME);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR),
                    ==, INTR_INTR_EN);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    qtest_quit(qts);
}

/* data_upd = 1 exposes the frame words as they arrive */
static void test_data_upd_live(void)
{
    QTestState *qts = sgpio_qtest_init();

    mon_config(qts, SGPIO_MON0_BASE, STATUS_EN | STATUS_DATA_UPD, 0x0);

    qtest_writel(qts, SGPIO_MST0_BASE + MST_DATA(0), 0x11);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INITIATOR(0)),
                    ==, 0x11);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR) &
                    INTR_NEW_FRAME, ==, 0);

    qtest_writel(qts, SGPIO_MST0_BASE + MST_DATA(1), 0x22);
    qtest_writel(qts, SGPIO_MST0_BASE + MST_DATA(2), 0x33);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INITIATOR(1)),
                    ==, 0x22);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INITIATOR(2)),
                    ==, 0x33);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR) &
                    INTR_NEW_FRAME, ==, INTR_NEW_FRAME);

    qtest_quit(qts);
}

/* TARGETn mirrors what the master samples on SDataIn (input0..input7) */
static void test_target_frame(void)
{
    QTestState *qts = sgpio_qtest_init();
    g_autofree char *mst0 = sgpio_find_device(qts, "linkedsemi-sgpio", 0);
    const uint32_t frame[MON_WORDS] = { 0x1, 0x2, 0x3 };
    const uint32_t target[MON_WORDS] = { 0x11111111, 0x22222222, 0x33333333 };
    unsigned i;

    mon_config(qts, SGPIO_MON0_BASE, STATUS_EN, 0x0);
    for (i = 0; i < MON_WORDS; i++) {
        g_autofree char *prop = g_strdup_printf("input%u", i);

        qtest_qmp_assert_success(qts,
            "{'execute':'qom-set','arguments':{'path':%s,'property':%s,"
            "'value':%u}}", mst0, prop, target[i]);
    }
    mst_send_frame(qts, SGPIO_MST0_BASE, frame);

    for (i = 0; i < MON_WORDS; i++) {
        g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_TARGET(i)),
                        ==, target[i]);
    }

    qtest_quit(qts);
}

/* en = 0: the monitor ignores the bus */
static void test_enable_gate(void)
{
    QTestState *qts = sgpio_qtest_init();
    const uint32_t frame[MON_WORDS] = { 0x1, 0x2, 0x3 };

    mst_send_frame(qts, SGPIO_MST0_BASE, frame);

    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INITIATOR(0)),
                    ==, 0);
    g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INTR), ==, 0);
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    qtest_quit(qts);
}

/* monitor1 is wired to MST1, monitor0 stays silent */
static void test_monitor1_pairs_with_mst1(void)
{
    QTestState *qts = sgpio_qtest_init();
    const uint32_t frame[MON_WORDS] = { 0x01020304, 0x05060708, 0x090a0b0c };
    unsigned i;

    mon_config(qts, SGPIO_MON1_BASE, STATUS_EN, 0x0);
    qtest_writel(qts, SGPIO_MON1_BASE + MON_INTR, INTR_INTR_EN);
    mst_send_frame(qts, SGPIO_MST1_BASE, frame);

    for (i = 0; i < MON_WORDS; i++) {
        g_assert_cmphex(qtest_readl(qts, SGPIO_MON1_BASE + MON_INITIATOR(i)),
                        ==, frame[i]);
        g_assert_cmphex(qtest_readl(qts, SGPIO_MON0_BASE + MON_INITIATOR(i)),
                        ==, 0);
    }
    g_assert_true(sgpio_plic_pending(qts, SGPIO_MON1_IRQ));
    g_assert_false(sgpio_plic_pending(qts, SGPIO_MON0_IRQ));

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/reset-values",
                   test_reset_values);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/frame-capture",
                   test_frame_capture);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/new-frame-w1c",
                   test_new_frame_w1c);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/valid-frame",
                   test_valid_frame);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/irq-gated-by-intr-en",
                   test_irq_gated_by_intr_en);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/data-upd-live",
                   test_data_upd_live);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/target-frame",
                   test_target_frame);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/enable-gate",
                   test_enable_gate);
    qtest_add_func("/riscv/linkedsemi-sgpio-monitor/monitor1-pairs-with-mst1",
                   test_monitor1_pairs_with_mst1);

    return g_test_run();
}


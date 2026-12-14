/*
 * DWC_ssi external DMA handshake tests (SSIC_HAS_DMA == 1).
 *
 * Local-only tests for the linkedsemi_c machine model. Protocol reference:
 * DWC_ssi databook 1.03a section 2.12 (see the task plan under
 * build/agent/ahb-dma-hw-handshake/).
 */

#include "qemu/osdep.h"
#include "libqtest.h"
#include "qapi/qmp/qdict.h"
#include "qapi/qmp/qlist.h"

#define FWSPI_BASE    0x61000000UL

#define SSI_DMACR     0x04c
#define SSI_DMATDLR   0x050
#define SSI_DMARDLR   0x054
#define SSI_CTRLR0    0x000
#define SSI_CTRLR1    0x004
#define SSI_SSIENR    0x008
#define SSI_SER       0x010
#define SSI_BAUDR     0x014
#define SSI_DR        0x060

#define DMACR_RDMAE   (1u << 0)
#define DMACR_TDMAE   (1u << 1)

/* CTRLR0 (HSSI layout): TMOD = 2 (receive only) at bits 11:10,
 * DFS = 7 (8 bits) at bits 4:0, Motorola SPI */
#define CTRLR0_RO     ((2u << 10) | (7u << 0))

/*
 * Locate a device by child type and device-id under /machine/unattached.
 * The machine creates four dwc-ssi controllers, so the type alone is not
 * enough to pick the fwqspi instance (device-id 0).
 */
static char *find_device(QTestState *qts, const char *child_type, int id)
{
    QDict *resp;
    QList *children;
    QListEntry *entry;
    char *found = NULL;

    resp = qtest_qmp(qts,
        "{ 'execute': 'qom-list', 'arguments': { 'path': '/machine/unattached' } }");
    g_assert_nonnull(resp);
    children = qdict_get_qlist(resp, "return");

    /*
     * Walk the list without consuming it: qlist_pop() inside a loop bounded
     * by qlist_size() visits only every other entry, and the QOM property
     * order is a hash order that shifts whenever the machine gains a device.
     */
    QLIST_FOREACH_ENTRY(children, entry) {
        QDict *child = qobject_to(QDict, qlist_entry_obj(entry));
        const char *name = qdict_get_str(child, "name");
        const char *type = qdict_get_try_str(child, "type");
        g_autofree char *cand = NULL;
        QDict *get;

        if (!type || strcmp(type, child_type) != 0) {
            continue;
        }
        cand = g_strdup_printf("/machine/unattached/%s", name);
        get = qtest_qmp(qts, "{ 'execute': 'qom-get',"
                             "  'arguments': { 'path': %s,"
                             "                 'property': 'device-id' } }",
                        cand);
        if (qdict_get_int(get, "return") == id) {
            found = g_steal_pointer(&cand);
            qobject_unref(get);
            break;
        }
        qobject_unref(get);
    }
    g_assert_nonnull(found);
    return found;
}

static void test_rx_watermark_req(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *ssi = find_device(qts, "child<dwc-ssi>", 0);
    bool req;
    int i;

    /* Note: qtest irq numbers are the line index within the named
     * list, so only one single-line intercept per QEMU instance. */
    qtest_irq_intercept_out_named(qts, ssi, "dma-rx-req");

    /* Enable receive DMA with a watermark of 3: the request threshold is
     * DMARDL + 1 = 4 (databook 2.12) */
    qtest_writel(qts, FWSPI_BASE + SSI_DMARDLR, 3);
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_RDMAE);
    req = qtest_get_irq(qts, 0);
    g_assert_false(req);    /* RX FIFO empty: below the watermark */

    /* Enable the controller in receive-only mode and shift in 8 frames:
     * the FIFO fills, crossing the threshold after the 4th frame */
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_RO);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, 7);  /* NDF = 7 -> 8 frames */
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);   /* SCKDV = 2 (clock on) */
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);     /* select CS0 */
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_DR, 0xff);   /* dummy: kick the shift */

    req = qtest_get_irq(qts, 0);
    g_assert_true(req);     /* RX FIFO >= 4 entries */

    /* Drain to exactly 4 entries: still at the threshold */
    for (i = 0; i < 4; i++) {
        qtest_readl(qts, FWSPI_BASE + SSI_DR);
    }
    req = qtest_get_irq(qts, 0);
    g_assert_true(req);     /* RX FIFO == 4 entries */

    /* One more read drops below the threshold: req deasserts */
    qtest_readl(qts, FWSPI_BASE + SSI_DR);
    req = qtest_get_irq(qts, 0);
    g_assert_false(req);    /* RX FIFO == 3 entries */

    qtest_quit(qts);
}

static void test_rx_single(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *ssi = find_device(qts, "child<dwc-ssi>", 0);

    qtest_irq_intercept_out_named(qts, ssi, "dma-rx-single");

    qtest_writel(qts, FWSPI_BASE + SSI_DMARDLR, 0);
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_RDMAE);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_RO);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, 1);  /* 2 frames */
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);

    g_assert_false(qtest_get_irq(qts, 0));  /* empty FIFO */

    qtest_writel(qts, FWSPI_BASE + SSI_DR, 0xff);   /* shift 2 frames in */
    g_assert_true(qtest_get_irq(qts, 0));   /* data available */

    /* Drain completely: single deasserts */
    qtest_readl(qts, FWSPI_BASE + SSI_DR);
    qtest_readl(qts, FWSPI_BASE + SSI_DR);
    g_assert_false(qtest_get_irq(qts, 0));

    qtest_quit(qts);
}

static void test_rx_ack_loop(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *ssi = find_device(qts, "child<dwc-ssi>", 0);

    qtest_irq_intercept_out_named(qts, ssi, "dma-rx-req");

    /* Watermark 0: any data asserts the request */
    qtest_writel(qts, FWSPI_BASE + SSI_DMARDLR, 0);
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_RDMAE);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_RO);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, 1);  /* 2 frames */
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);   /* SCKDV = 2 (clock on) */
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);     /* select CS0 */
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_DR, 0xff);

    g_assert_true(qtest_get_irq(qts, 0));

    /* Rising ack: request drops; the wired DMAC replies by dropping the
     * ack and the request re-asserts while the data is still above the
     * threshold (full handshaking loop, databook 2.12) */
    qtest_set_irq_in(qts, ssi, "dma-rx-ack", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));

    /* Drain to exactly the threshold (DMARDL + 1 = 1): still re-asserts */
    qtest_readl(qts, FWSPI_BASE + SSI_DR);
    qtest_set_irq_in(qts, ssi, "dma-rx-ack", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));

    /* Below the threshold: the request stays deasserted */
    qtest_readl(qts, FWSPI_BASE + SSI_DR);
    g_assert_false(qtest_get_irq(qts, 0));
    qtest_set_irq_in(qts, ssi, "dma-rx-ack", 0, 1);
    g_assert_false(qtest_get_irq(qts, 0));

    qtest_quit(qts);
}

static void test_rx_single_ack_loop(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *ssi = find_device(qts, "child<dwc-ssi>", 0);

    qtest_irq_intercept_out_named(qts, ssi, "dma-rx-single");

    /* Watermark above the frame count: only the single line fires */
    qtest_writel(qts, FWSPI_BASE + SSI_DMARDLR, 3);
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_RDMAE);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_RO);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, 1);  /* 2 frames */
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_DR, 0xff);

    g_assert_true(qtest_get_irq(qts, 0));   /* data available */

    /* Rising ack: single drops (ack latch, databook 2.12) */
    qtest_set_irq_in(qts, ssi, "dma-rx-ack", 0, 1);
    g_assert_false(qtest_get_irq(qts, 0));

    /* The wired DMAC drops the ack again; the next FIFO update
     * re-asserts single while data is still present */
    qtest_readl(qts, FWSPI_BASE + SSI_DR);
    g_assert_true(qtest_get_irq(qts, 0));

    /* Drain completely: single deasserts for good */
    qtest_readl(qts, FWSPI_BASE + SSI_DR);
    g_assert_false(qtest_get_irq(qts, 0));

    /* Ack loop on an empty FIFO: single stays deasserted */
    qtest_set_irq_in(qts, ssi, "dma-rx-ack", 0, 1);
    g_assert_false(qtest_get_irq(qts, 0));

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    qtest_add_func("dwc-ssi-hs/rx-watermark-req", test_rx_watermark_req);
    qtest_add_func("dwc-ssi-hs/rx-single", test_rx_single);
    qtest_add_func("dwc-ssi-hs/rx-ack-loop", test_rx_ack_loop);
    qtest_add_func("dwc-ssi-hs/rx-single-ack-loop", test_rx_single_ack_loop);
    return g_test_run();
}

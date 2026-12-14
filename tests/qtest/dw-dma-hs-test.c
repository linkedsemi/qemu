/*
 * DW_ahb_dmac hardware handshaking protocol tests.
 *
 * Local-only tests for the linkedsemi_c machine model. Protocol reference:
 * DW_ahb_dmac databook 2.20a sections 3.7 (see the task plan under
 * build/agent/ahb-dma-hw-handshake/).
 */

#include "qemu/osdep.h"
#include "libqtest.h"
#include "qapi/qmp/qdict.h"
#include "qapi/qmp/qlist.h"

#define DMA_BASE       0x1200000UL

/* Global registers */
#define DMA_CFG        0x398
#define DMA_CHEN       0x3a0
#define DMA_RAW_TFR    0x2c0
#define DMA_RAW_BLOCK  0x2c8
#define DMA_RAW_ERR    0x2e0

/* Channel 0 registers */
#define CH_SAR         0x000
#define CH_DAR         0x008
#define CH_LLP         0x010
#define CH_CTL_LO      0x018
#define CH_CTL_HI      0x01c
#define CH_CFG_LO      0x040
#define CH_CFG_HI      0x044

/* CTL_LO fields */
#define CTL_LO_INT_EN            (1u << 0)
#define CTL_LO_DST_TR_WIDTH(x)   ((x) << 1)
#define CTL_LO_SRC_TR_WIDTH(x)   ((x) << 4)
#define CTL_LO_DINC_NOCHANGE     (2u << 7)
#define CTL_LO_DINC_DEC          (1u << 7)
#define CTL_LO_SINC_NOCHANGE     (2u << 9)
#define CTL_LO_SINC_DEC          (1u << 9)
#define CTL_LO_DEST_MSIZE(x)     ((x) << 11)
#define CTL_LO_SRC_MSIZE(x)      ((x) << 14)
#define CTL_LO_TT_FC(x)          ((x) << 20)
#define CTL_LO_LLP_DST_EN        (1u << 27)
#define CTL_LO_LLP_SRC_EN        (1u << 28)

#define CTL_HI_BLOCK_TS(x)       ((x) & 0xfff)

#define SRC_ADDR    0xc1000000UL
#define DST_ADDR    0xc2000000UL
#define LLI_ADDR    0xc3000000UL

/* DWC_ssi (fwspi) registers used by the end-to-end tests */
#define FWSPI_BASE    0x61000000UL
#define SSI_CTRLR0    0x000
#define SSI_CTRLR1    0x004
#define SSI_SSIENR    0x008
#define SSI_SER       0x010
#define SSI_BAUDR     0x014
#define SSI_TXFLR     0x020
#define SSI_RXFLR     0x024
#define SSI_DMACR     0x04c
#define SSI_DMATDLR   0x050
#define SSI_DMARDLR   0x054
#define SSI_DR        0x060

#define DMACR_RDMAE   (1u << 0)
#define DMACR_TDMAE   (1u << 1)

/* CTRLR0 (HSSI layout): TMOD at bits 11:10 (2 = receive only,
 * 1 = transmit only), DFS = 7 (8 bits) at bits 4:0, Motorola SPI */
#define CTRLR0_RO     ((2u << 10) | (7u << 0))
#define CTRLR0_TO     ((1u << 10) | (7u << 0))
#define CTRLR0_TR_SRL ((0u << 10) | (7u << 0) | (1u << 13))

/* Locate the dw_dma_sw_ahb device QOM path under /machine/unattached. */
static char *find_dma_device(QTestState *qts)
{
    QDict *resp;
    QList *children;
    QListEntry *entry;
    char *found = NULL;

    resp = qtest_qmp(qts,
        "{ 'execute': 'qom-list', 'arguments': { 'path': '/machine/unattached' } }");
    g_assert_nonnull(resp);
    /* qom-list returns the property list directly in "return" */
    children = qdict_get_qlist(resp, "return");

    /* Walk without consuming; see dwc-ssi-hs-test.c find_device() */
    QLIST_FOREACH_ENTRY(children, entry) {
        QDict *child = qobject_to(QDict, qlist_entry_obj(entry));
        const char *name = qdict_get_str(child, "name");
        const char *type = qdict_get_try_str(child, "type");

        if (type && strcmp(type, "child<dw_dma_sw_ahb>") == 0) {
            found = g_strdup_printf("/machine/unattached/%s", name);
            break;
        }
    }
    g_assert_nonnull(found);
    return found;
}

/* Program channel 0 for a memory-to-peripheral transfer with the
 * destination on handshake interface 0 (hardware handshaking). */
static void setup_m2p_channel(QTestState *qts, uint32_t block_ts,
                              uint32_t msize_enc)
{
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);   /* HS_SEL = 0: hardware */
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);   /* DEST_PER = 0 */
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(1) /* M2P, DMAC flow ctrl */ |
                 CTL_LO_SRC_TR_WIDTH(2)          /* 4 bytes */ |
                 CTL_LO_DST_TR_WIDTH(2)          /* 4 bytes */ |
                 CTL_LO_DEST_MSIZE(msize_enc) |
                 CTL_LO_DINC_NOCHANGE);          /* peripheral FIFO address */
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(block_ts));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);     /* DMA_EN */
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts); /* enable channel 0 */
}

static void test_hs_m2p_burst(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[8], buf[8];
    bool ack;
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0xaabb0000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 8 items of 4 bytes, 4 items per burst transaction */
    setup_m2p_channel(qts, 8, 1);

    /* Channel enabled but no request yet: nothing copied, ack low */
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0);
    g_assert_false(qtest_get_irq(qts, 0));

    /* Rising req: one burst transaction (4 items of 4 bytes, delivered
     * as 4 beats at the fixed address: the last beat wins in RAM) */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    ack = qtest_get_irq(qts, 0);
    g_assert_true(ack);
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0xaabb0003u);

    /* Falling req: ack deasserted. The intercepted ack level is not
     * asserted here: with the machine wiring in place the intercepted
     * line forwards to the SSI, and the deassert semantics are covered
     * end-to-end by dwc-ssi-hs/rx-ack-loop. */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* Second request completes the block. The destination is a fixed
     * FIFO address (DINC = no change): each beat overwrites it.
     * The channel is auto-disabled and Tfr is raised. */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0xaabb0007u);
    /* Source address advanced over the whole block (8 items) */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + 32);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);

    qtest_quit(qts);
}

static void test_hs_m2p_single_region(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[6], buf[6];
    int i;

    for (i = 0; i < 6; i++) {
        src[i] = 0x11220000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 6 items, 4 items per burst: after the first burst the block enters
     * the Single Transaction Region (2 items left < 4). */
    setup_m2p_channel(qts, 6, 1);

    /* Burst transaction: 4 items, 4 beats at the fixed address */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0x11220003u);   /* last beat */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* In the Single Transaction Region the single line alone drives the
     * transaction: 1 item (overwrites the fixed FIFO address) */
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x11220004u);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    /* Second single request completes the block */
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x11220005u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    /* Source advanced over the whole block (6 items) */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + 24);

    qtest_quit(qts);
}

static void test_hs_m2p_early_terminated(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[6], buf[6];
    int i;

    for (i = 0; i < 6; i++) {
        src[i] = 0x11220000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 6 items, 4 items per burst: the second burst request is issued
     * while the block is already in the Single Transaction Region and
     * is early-terminated to the remaining 2 items. */
    setup_m2p_channel(qts, 6, 1);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0x11220003u);   /* last beat */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x11220005u);   /* last beat of 2 */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + 24);

    qtest_quit(qts);
}

/* Program channel 0 for a peripheral-to-memory transfer with the source
 * on handshake interface 0 (hardware handshaking). */
static void setup_p2m_channel(QTestState *qts, uint32_t block_ts,
                              uint32_t msize_enc)
{
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);   /* HS_SEL = 0: hardware */
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);   /* SRC_PER = 0 */
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(2) /* P2M, DMAC flow ctrl */ |
                 CTL_LO_SRC_TR_WIDTH(2)          /* 4 bytes */ |
                 CTL_LO_DST_TR_WIDTH(2)          /* 4 bytes */ |
                 CTL_LO_SRC_MSIZE(msize_enc) |
                 CTL_LO_SINC_NOCHANGE);          /* peripheral FIFO address */
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(block_ts));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);     /* DMA_EN */
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts); /* enable channel 0 */
}

static void test_hs_p2m_burst(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[8];
    bool ack;
    int i;

    /* One item at the fixed FIFO address: every beat reads the same
     * value, so the destination receives it repeatedly */
    src[0] = 0xaabb0000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 8 items of 4 bytes, 4 items per burst transaction */
    setup_p2m_channel(qts, 8, 1);

    /* Channel enabled but no request yet: nothing copied */
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0);

    /* Rising req: one burst transaction (4 beats from the fixed FIFO
     * address, one item each) */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    ack = qtest_get_irq(qts, 0);
    g_assert_true(ack);
    qtest_memread(qts, DST_ADDR, buf, 16);
    for (i = 0; i < 4; i++) {
        g_assert_cmphex(buf[i], ==, 0xaabb0000u);
    }
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* Second request completes the block: destination advanced by
     * another 16 bytes of the same item */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR + 16, buf, 16);
    for (i = 0; i < 4; i++) {
        g_assert_cmphex(buf[i], ==, 0xaabb0000u);
    }
    /* Source stayed at the FIFO address, destination advanced */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR + 32);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);

    qtest_quit(qts);
}

static void test_hs_p2m_single_region(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[6];
    int i;

    src[0] = 0x11220000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 6 items, 4 items per burst: after the first burst the block enters
     * the Single Transaction Region (2 items left < 4). */
    setup_p2m_channel(qts, 6, 1);

    /* Burst transaction: 4 items from the fixed FIFO address */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 16);
    for (i = 0; i < 4; i++) {
        g_assert_cmphex(buf[i], ==, 0x11220000u);
    }
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* In the Single Transaction Region the single line alone drives the
     * transaction: 1 item per single */
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR + 16, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x11220000u);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    /* Second single request completes the block */
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    qtest_memread(qts, DST_ADDR + 20, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x11220000u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    /* Source fixed, destination advanced over the whole block (6 items) */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR + 24);

    qtest_quit(qts);
}

static void test_hs_p2m_early_terminated(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[6];
    int i;

    src[0] = 0x11220000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 6 items, 4 items per burst: the second burst request is issued
     * while the block is already in the Single Transaction Region and
     * is early-terminated to the remaining 2 items. */
    setup_p2m_channel(qts, 6, 1);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 16);
    for (i = 0; i < 4; i++) {
        g_assert_cmphex(buf[i], ==, 0x11220000u);
    }
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR + 16, buf, 8);
    g_assert_cmphex(buf[0], ==, 0x11220000u);
    g_assert_cmphex(buf[1], ==, 0x11220000u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR + 24);

    qtest_quit(qts);
}

/* Program channel 0 for a plain memory-to-memory transfer (no
 * handshaking; runs to completion on channel enable). */
static void setup_m2m_channel(QTestState *qts, uint32_t block_ts)
{
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(0) /* M2M */ |
                 CTL_LO_SRC_TR_WIDTH(2)          /* 4 bytes */ |
                 CTL_LO_DST_TR_WIDTH(2)          /* 4 bytes */ |
                 CTL_LO_SRC_MSIZE(1) | CTL_LO_DEST_MSIZE(1));
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(block_ts));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);     /* DMA_EN */
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts); /* enable channel 0 */
}

static void test_m2m_block(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[16], buf[16];
    int i;

    for (i = 0; i < 16; i++) {
        src[i] = 0x13570000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    /* 16 items of 4 bytes, no handshake: runs inline on enable */
    setup_m2m_channel(qts, 16);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 16; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 64);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR + 64);

    qtest_quit(qts);
}

static void test_m2m_lli_chain(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[16], buf[16], lli[14];
    uint32_t ctllo1, ctllo2;
    int i;

    for (i = 0; i < 16; i++) {
        src[i] = 0x24680000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    /* Two chained LLIs of 8 items each: the first links to the second
     * (LLP_SRC_EN | LLP_DST_EN), the second terminates the chain */
    ctllo1 = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
             CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
             CTL_LO_SRC_MSIZE(1) | CTL_LO_DEST_MSIZE(1) |
             CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN;
    ctllo2 = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
             CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
             CTL_LO_SRC_MSIZE(1) | CTL_LO_DEST_MSIZE(1);

    memset(lli, 0, sizeof(lli));
    lli[0] = SRC_ADDR;                 /* LLI 1: SAR */
    lli[1] = DST_ADDR;                 /* LLI 1: DAR */
    lli[2] = LLI_ADDR + 28;            /* LLI 1: LLP -> LLI 2 */
    lli[3] = ctllo1;
    lli[4] = 8;                        /* LLI 1: BLOCK_TS */
    lli[7] = SRC_ADDR + 32;            /* LLI 2: SAR */
    lli[8] = DST_ADDR + 32;            /* LLI 2: DAR */
    lli[9] = 0;                        /* LLI 2: LLP = end of chain */
    lli[10] = ctllo2;
    lli[11] = 8;                       /* LLI 2: BLOCK_TS */
    qtest_memwrite(qts, LLI_ADDR, lli, sizeof(lli));

    qtest_writel(qts, DMA_BASE + CH_LLP, LLI_ADDR);
    /* Like dwc_dostart(): enable block chaining in CTL_LO before CH_EN */
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 16; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 64);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR + 64);

    qtest_quit(qts);
}

/* End-to-end peripheral-to-memory transfer through the wired SSI
 * handshake (interface 1 = SSI RX): 16 bytes shifted into the SSI RX
 * FIFO are drained by the DMA into RAM in two 8-item bursts. */
static void test_ssi_p2m_dma(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");

    /* DMA channel 0: P2M from handshake interface 1, 16 items of
     * 1 byte, 8 items per burst, incrementing destination */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);         /* HW handshake */
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 1u << 7);   /* SRC_PER = 1 */
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(2) /* P2M */ |
                 CTL_LO_SRC_TR_WIDTH(0)          /* 1 byte */ |
                 CTL_LO_DST_TR_WIDTH(2)          /* 4 bytes */ |
                 CTL_LO_SRC_MSIZE(2)             /* 8 items */ |
                 CTL_LO_SINC_NOCHANGE);          /* SSI FIFO address */
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(16));
    qtest_writel(qts, DMA_BASE + CH_SAR, FWSPI_BASE + SSI_DR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts);

    /* SSI: receive-only, 16 frames, receive watermark 7 (threshold 8) */
    qtest_writel(qts, FWSPI_BASE + SSI_DMARDLR, 7);
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_RDMAE);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_RO);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, 15);     /* NDF = 15 */
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);

    /* Kick: 16 frames shift into the RX FIFO; the wired handshake
     * drains them via two burst requests */
    qtest_writel(qts, FWSPI_BASE + SSI_DR, 0x9f);

    g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_RXFLR), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    /* Source stayed at the FIFO address, destination advanced */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, FWSPI_BASE + SSI_DR);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                    ==, DST_ADDR + 16);

    qtest_quit(qts);
}

/* End-to-end memory-to-peripheral transfer through the wired SSI
 * handshake (interface 0 = SSI TX): 16 bytes are pushed into the SSI TX
 * FIFO in two 8-item bursts and shifted out one beat at a time. */
static void test_ssi_m2p_dma(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[4];
    int i;

    for (i = 0; i < 4; i++) {
        src[i] = 0x5a5a5a00u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));

    /* DMA channel 0: M2P to handshake interface 0, 16 items of
     * 1 byte, 8 items per burst */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);         /* HW handshake */
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);         /* DEST_PER = 0 */
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(1) /* M2P */ |
                 CTL_LO_SRC_TR_WIDTH(0)          /* 1 byte */ |
                 CTL_LO_DST_TR_WIDTH(0)          /* 1 byte */ |
                 CTL_LO_DEST_MSIZE(2)            /* 8 items */ |
                 CTL_LO_DINC_NOCHANGE);          /* SSI FIFO address */
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(16));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, FWSPI_BASE + SSI_DR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts);

    /* SSI: transmit-only, transmit watermark 7: the request fires as
     * soon as the empty FIFO has space */
    qtest_writel(qts, FWSPI_BASE + SSI_DMATDLR, 7);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_TO);
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
    /* TDMAE raises the first request: enable it last so the DMA's
     * pushes happen with the SSI already enabled */
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_TDMAE);

    /* Every byte pushed by the DMA is shifted out immediately, so the
     * FIFO is empty at the end and the block completed */
    g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_TXFLR), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 16);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                    ==, FWSPI_BASE + SSI_DR);

    qtest_quit(qts);
}

/* ---- Boundary-condition tests ---- */

static void test_m2m_single_item(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[1], buf[1];

    src[0] = 0xdead0001u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    /* BLOCK_TS = 1: the smallest possible block */
    setup_m2m_channel(qts, 1);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    g_assert_cmphex(buf[0], ==, 0xdead0001u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);

    qtest_quit(qts);
}

static void test_m2m_max_block(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree uint32_t *src = g_malloc0(4095 * 4 + 4);
    g_autofree uint32_t *buf = g_malloc0(4095 * 4 + 4);
    uint32_t i;

    for (i = 0; i < 4095; i++) {
        src[i] = 0xa5a50000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, 4095 * 4);
    qtest_memwrite(qts, DST_ADDR, buf, 4095 * 4);

    /* BLOCK_TS = 4095: the 12-bit field maximum (64 FIFO-sized
     * chunks of 64 items plus a 63-item tail) */
    setup_m2m_channel(qts, 4095);

    qtest_memread(qts, DST_ADDR, buf, 4095 * 4);
    for (i = 0; i < 4095; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 4095 * 4);

    qtest_quit(qts);
}

static void test_m2m_width1_odd(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint8_t src[17], buf[17];
    int i;

    for (i = 0; i < 17; i++) {
        src[i] = 0x40 + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    /* 1-byte items, odd count: exercises the partial FIFO chunk and
     * byte-granular address advancement */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                 CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(0) |
                 CTL_LO_SRC_MSIZE(1) | CTL_LO_DEST_MSIZE(1));
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(17));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 17; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);

    qtest_quit(qts);
}

static void test_m2m_lli_3blocks(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[18], buf[18], lli[21];
    uint32_t ctllo1, ctllo2;
    int i;

    for (i = 0; i < 18; i++) {
        src[i] = 0x33330000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    /* Three chained LLIs with unequal sizes (1, 16, 1 items): the
     * middle one is chained at both ends, the last one terminates */
    ctllo1 = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
             CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
             CTL_LO_SRC_MSIZE(1) | CTL_LO_DEST_MSIZE(1) |
             CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN;
    ctllo2 = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
             CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
             CTL_LO_SRC_MSIZE(1) | CTL_LO_DEST_MSIZE(1);

    memset(lli, 0, sizeof(lli));
    lli[0] = SRC_ADDR;                  lli[1] = DST_ADDR;
    lli[2] = LLI_ADDR + 28;             lli[3] = ctllo1;  lli[4] = 1;
    lli[7] = SRC_ADDR + 4;              lli[8] = DST_ADDR + 4;
    lli[9] = LLI_ADDR + 56;             lli[10] = ctllo1; lli[11] = 16;
    lli[14] = SRC_ADDR + 68;            lli[15] = DST_ADDR + 68;
    lli[16] = 0;                        lli[17] = ctllo2; lli[18] = 1;
    qtest_memwrite(qts, LLI_ADDR, lli, sizeof(lli));

    qtest_writel(qts, DMA_BASE + CH_LLP, LLI_ADDR);
    /* Like dwc_dostart(): enable block chaining in CTL_LO before CH_EN */
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 18; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 72);

    qtest_quit(qts);
}

/* A stale LLP register value with no LLP_EN bits in CTL_LO: the
 * channel must run the register-programmed block, not fetch the LLI
 * (block chaining is only enabled by CTL_LO.LLP_SRC_EN/LLP_DST_EN). */
static void test_m2m_stale_llp(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[16], buf[16];
    int i;

    for (i = 0; i < 16; i++) {
        src[i] = 0x77770000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    /* LLP points at unwritten memory (all zeroes): must be ignored */
    qtest_writel(qts, DMA_BASE + CH_LLP, LLI_ADDR);

    /* CTL_LO without LLP_EN bits: register-programmed M2M block */
    setup_m2m_channel(qts, 16);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 16; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);

    qtest_quit(qts);
}

/* BLOCK_TS = 1 with a 4-item burst: the block starts inside the Single
 * Transaction Region, so the single line alone must drive the transfer. */
static void test_hs_m2p_single_from_start(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[1];

    src[0] = 0x9abc0000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_m2p_channel(qts, 1, 1);

    /* No req: a single request suffices */
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    g_assert_cmphex(buf[0], ==, 0x9abc0000u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    qtest_quit(qts);
}

/* BLOCK_TS == burst size: the block never enters the Single Transaction
 * Region and completes with exactly one burst request. */
static void test_hs_m2p_boundary(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[4], buf[4];
    int i;

    for (i = 0; i < 4; i++) {
        src[i] = 0x11120000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_m2p_channel(qts, 4, 1);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    g_assert_cmphex(buf[0], ==, 0x11120003u);   /* last beat at fixed addr */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* The request is asserted before the channel is enabled: the level is
 * latched and the transfer must still run once the channel enables
 * (the historical -110 timeout scenario). */
static void test_hs_m2p_req_before_enable(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[8], buf[8];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0x12340000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* Request first, enable second */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    setup_m2p_channel(qts, 8, 1);

    /* The latched level drives the first burst without a fresh edge
     * (the historical -110 scenario: the request was missed entirely) */
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0x12340003u);   /* 4 items done */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0x1);

    /* The ack loop dropped the request: a fresh one completes the block */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0x12340007u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* The peripheral drops the request in the middle of a block: the
 * channel must wait in HS_WAIT and resume on the next request. */
static void test_hs_m2p_req_drop_mid_block(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[8], buf[8];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0xbeef0000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_m2p_channel(qts, 8, 1);

    /* First request: one burst (4 items), 4 items left */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0xbeef0003u);   /* last beat */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* Request dropped: the channel waits, nothing more is copied and
     * the block is not complete (CTL_HI reads the items transferred) */
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0xbeef0003u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_CTL_HI), ==, 4);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0x1);

    /* Second request completes the block */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0xbeef0007u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

static void test_hs_p2m_single_from_start(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[1];

    src[0] = 0x9abc0000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_p2m_channel(qts, 1, 1);

    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    g_assert_cmphex(buf[0], ==, 0x9abc0000u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);

    qtest_quit(qts);
}

static void test_hs_p2m_boundary(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[4];
    int i;

    src[0] = 0x11120000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_p2m_channel(qts, 4, 1);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 4; i++) {
        g_assert_cmphex(buf[i], ==, 0x11120000u);   /* fixed source repeat */
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR + 16);

    qtest_quit(qts);
}

static void test_hs_p2m_req_before_enable(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[8];
    int i;

    src[0] = 0x12340000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* Request first, enable second */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    setup_p2m_channel(qts, 8, 1);

    /* The latched level drives the first burst without a fresh edge */
    qtest_memread(qts, DST_ADDR, buf, 16);
    for (i = 0; i < 4; i++) {
        g_assert_cmphex(buf[i], ==, 0x12340000u);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0x1);

    /* The ack loop dropped the request: a fresh one completes the block */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 8; i++) {
        g_assert_cmphex(buf[i], ==, 0x12340000u);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* Interface 7 (the highest of 8): same handshake protocol, proving the
 * full interface range is functional. No peripheral is wired there, so
 * a held-high request drains the block (peripheral without ack loop). */
static void test_hs_m2p_iface7(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[8], buf[8];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0x77aa0000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* M2P with DEST_PER = 7: the channel binds to interface 7 */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);          /* HW handshake */
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 7u << 11);   /* DEST_PER = 7 */
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(1) /* M2P */ |
                 CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
                 CTL_LO_DEST_MSIZE(1) | CTL_LO_DINC_NOCHANGE);
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(8));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts);

    /* Request on line 7; the ack is the 7th line of the ack list */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 7, 1);
    g_assert_true(qtest_get_irq(qts, 7));
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0x77aa0007u);   /* last beat of the block */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 7, 0);

    /* Interfaces 0/1 keep their own lines: no cross-talk */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_CFG_HI), ==, 7u << 11);

    qtest_quit(qts);
}


/* ---- AXI DMA (dw_dma_sw_axi) M2P/P2M hardware handshake tests ---- */

#define AXI_DMA_BASE     0x65100000UL
#define AXI_DMA_CFG      0x010
#define AXI_CHEN         0x018
#define AXI_CH_BASE(n)   (AXI_DMA_BASE + 0x100 + (n) * 0x100)
#define AXI_CH_SAR       0x000
#define AXI_CH_BLOCK_TS  0x010
#define AXI_CH_CTL_LO    0x018
#define AXI_CH_DAR       0x008
#define AXI_CH_CFG_HI    0x024
#define AXI_CH_LLP       0x028
#define AXI_CH_STATUS    0x030
#define AXI_CH_INTSTATUS 0x088

/* CH_CTL_LO fields (AXI databook): SINC/DINC are one bit (1 = no change) */
#define AXI_CTL_LO(sinc, dinc, sw, dw, sms, dms) \
    (((sinc) << 4) | ((dinc) << 6) | ((sw) << 8) | ((dw) << 11) | \
     ((sms) << 14) | ((dms) << 18))

static char *find_axi_dma_device(QTestState *qts)
{
    QDict *resp;
    QList *children;
    QListEntry *entry;
    char *found = NULL;

    resp = qtest_qmp(qts,
        "{ 'execute': 'qom-list', 'arguments': { 'path': '/machine/unattached' } }");
    g_assert_nonnull(resp);
    children = qdict_get_qlist(resp, "return");

    /* Walk without consuming; see dwc-ssi-hs-test.c find_device() */
    QLIST_FOREACH_ENTRY(children, entry) {
        QDict *child = qobject_to(QDict, qlist_entry_obj(entry));
        const char *name = qdict_get_str(child, "name");
        const char *type = qdict_get_try_str(child, "type");

        if (type && strcmp(type, "child<dw_dma_sw_axi>") == 0) {
            found = g_strdup_printf("/machine/unattached/%s", name);
            break;
        }
    }
    g_assert_nonnull(found);
    return found;
}

/* Write a 64-byte LLI (SAR, DAR, BLOCK_TS+1 semantics, LLP, CTL_LO,
 * CTL_HI with LLI_LAST bit 30). */
static void axi_write_lli(QTestState *qts, uint64_t addr, uint64_t sar,
                          uint64_t dar, uint64_t llp, uint32_t items,
                          uint32_t ctl_lo, bool last)
{
    uint8_t lli[0x40] = { 0 };
    uint64_t v64;
    uint32_t v32;

    v64 = sar;
    memcpy(lli + 0x00, &v64, 8);
    v64 = dar;
    memcpy(lli + 0x08, &v64, 8);
    v32 = items - 1;
    memcpy(lli + 0x10, &v32, 4);
    v64 = llp;
    memcpy(lli + 0x18, &v64, 8);
    v32 = ctl_lo;
    memcpy(lli + 0x20, &v32, 4);
    v32 = last ? (1u << 30) : 0;
    memcpy(lli + 0x24, &v32, 4);
    qtest_memwrite(qts, addr, lli, sizeof(lli));
}

/* Program channel 0 for a peripheral transfer on handshake interface 0
 * (HS_SEL bits stay 0 = hardware handshaking) and enable it. */
static void axi_start_channel(QTestState *qts, uint32_t tt_fc)
{
    uint32_t cfg_hi = (tt_fc & 0x7) | (0u << 7) | (0u << 12);

    qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_CFG_HI, cfg_hi);
    qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_LLP, LLI_ADDR);
    qtest_writel(qts, AXI_DMA_BASE + AXI_DMA_CFG, 0x1);   /* DMAC_EN */
    qtest_writel(qts, AXI_DMA_BASE + AXI_CHEN, (1u << 8) | 1u);
    /* The transfer runs from a virtual-clock timer: advance to it */
    qtest_clock_step_next(qts);
}

/* With no peripheral wired the request line stays asserted and the
 * handshake bottom half drains the whole block (same semantics as the
 * AHB "peripheral without ack loop" case). */
static void test_axi_m2p_burst(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[8], buf[8];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0xaabb0000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 8 items, 4 bytes wide, 4 items per burst, fixed destination */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 8,
                  AXI_CTL_LO(0, 1, 2, 2, 1, 1), true);
    axi_start_channel(qts, 1 /* M2P */);

    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 16);
    g_assert_cmphex(buf[0], ==, 0xaabb0007u);   /* last beat of the block */
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_INTSTATUS) & 0x2,
                    ==, 0x2);   /* DMA_TFR_DONE */
    /* Source advanced over the block, destination stayed at the FIFO */
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                    ==, SRC_ADDR + 32);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_DAR),
                    ==, DST_ADDR);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

static void test_axi_p2m_burst(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[1], buf[8];
    int i;

    src[0] = 0x11220000u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* Fixed source FIFO, incrementing destination */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 8,
                  AXI_CTL_LO(1, 0, 2, 2, 1, 1), true);
    axi_start_channel(qts, 2 /* P2M */);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 8; i++) {
        g_assert_cmphex(buf[i], ==, 0x11220000u);
    }
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_INTSTATUS) & 0x2,
                    ==, 0x2);
    /* Source stayed at the FIFO, destination advanced */
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                    ==, SRC_ADDR);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_DAR),
                    ==, DST_ADDR + 32);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* A block that starts inside the Single Transaction Region: the single
 * line alone (no burst request at all) drives it to completion. */
static void test_axi_m2p_single_only(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[2], buf[2];

    src[0] = 0x66770000u;
    src[1] = 0x66770001u;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 2 items with a 4-item burst: inside the Single Transaction Region
     * from the start */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 2,
                  AXI_CTL_LO(0, 1, 2, 2, 1, 1), true);
    axi_start_channel(qts, 1 /* M2P */);

    /* No request: the single line alone completes the block */
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x66770001u);   /* last item */
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_INTSTATUS) & 0x2,
                    ==, 0x2);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    qtest_quit(qts);
}

/* Two chained LLIs (4 + 4 items): the handshake engine must advance to
 * the next LLI after the first block completes. */
static void test_axi_m2p_lli_chain(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[8], buf[8];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0x88990000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* LLI 1 (4 items, fixed DAR DST_ADDR) links to LLI 2 (4 items,
     * LLI_LAST, fixed DAR DST_ADDR+16): the two nodes write to
     * different fixed addresses, so skipping either one leaves its
     * destination word zero */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, LLI_ADDR + 0x40, 4,
                  AXI_CTL_LO(0, 1, 2, 2, 1, 1), false);
    axi_write_lli(qts, LLI_ADDR + 0x40, SRC_ADDR + 16, DST_ADDR + 16, 0, 4,
                  AXI_CTL_LO(0, 1, 2, 2, 1, 1), true);
    axi_start_channel(qts, 1 /* M2P */);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x88990003u);   /* last beat of LLI 1 */
    qtest_memread(qts, DST_ADDR + 16, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x88990007u);   /* last beat of LLI 2 */
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    /* Both blocks completed, then the whole transfer */
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_INTSTATUS) & 0x3,
                    ==, 0x3);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                    ==, SRC_ADDR + 32);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* ================= Extended scenario tests ================= */

#define AHB_CH_BASE(n)   (DMA_BASE + (n) * 0x58)

/* AHB M2M width sweep: 1/2/4/8-byte items with an odd item count,
 * byte-exact verification of the whole buffer. */
static void test_m2m_width_sweep(void)
{
    static const struct {
        uint32_t width_enc;
        uint32_t width;
    } cases[] = {
        { 0, 1 }, { 1, 2 }, { 2, 4 }, { 3, 8 },
    };
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint8_t src[8 * 33 + 8], buf[8 * 33 + 8];
    const uint32_t items = 33;
    size_t ci;
    uint32_t i;

    for (ci = 0; ci < G_N_ELEMENTS(cases); ci++) {
        uint32_t total = items * cases[ci].width;

        for (i = 0; i < total; i++) {
            src[i] = (uint8_t)(i * 7 + ci * 31 + 1);
        }
        qtest_memwrite(qts, SRC_ADDR, src, total);
        memset(buf, 0, sizeof(buf));
        qtest_memwrite(qts, DST_ADDR, buf, total);

        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                     CTL_LO_SRC_TR_WIDTH(cases[ci].width_enc) |
                     CTL_LO_DST_TR_WIDTH(cases[ci].width_enc));
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(items));
        qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
        qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_memread(qts, DST_ADDR, buf, total);
        g_assert_cmpmem(buf, total, src, total);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                        ==, SRC_ADDR + total);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                        ==, DST_ADDR + total);
    }

    qtest_quit(qts);
}

/* AHB M2M with a decrementing destination address: the block is written
 * at the initial (high) DAR and DAR then steps down by the transaction
 * size (the model's per-transaction decrement semantics). */
static void test_m2m_dinc_decrement(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[8], buf[8], zeros[16] = { 0 };
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0xdec00000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, zeros, sizeof(zeros));

    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                 CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
                 CTL_LO_DINC_DEC);
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(8));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR + 32);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    /* The single transaction lands at the initial DAR; the end value of
     * DAR has stepped down by the transaction size */
    qtest_memread(qts, DST_ADDR + 32, buf, sizeof(buf));
    for (i = 0; i < 8; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 32);

    qtest_quit(qts);
}

/* AHB M2M LLI chain of 10 blocks (16 items of 4 bytes each, 640 bytes
 * total): the LLI engine must walk every node and stop at LLP == 0. */
static void test_m2m_lli_10blocks(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t lli[10 * 7];
    uint8_t src[10 * 64], buf[10 * 64];
    uint32_t ctllo_chain, ctllo_last;
    int b, i;

    for (b = 0; b < 10; b++) {
        for (i = 0; i < 64; i++) {
            src[b * 64 + i] = (uint8_t)(b * 64 + i + 0x40);
        }
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    ctllo_chain = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                  CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
                  CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN;
    ctllo_last = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                 CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2);

    memset(lli, 0, sizeof(lli));
    for (b = 0; b < 10; b++) {
        lli[b * 7 + 0] = SRC_ADDR + b * 64;     /* SAR */
        lli[b * 7 + 1] = DST_ADDR + b * 64;     /* DAR */
        lli[b * 7 + 2] = (b < 9) ? LLI_ADDR + (b + 1) * 28 : 0;   /* LLP */
        lli[b * 7 + 3] = (b < 9) ? ctllo_chain : ctllo_last;
        lli[b * 7 + 4] = 16;                    /* BLOCK_TS */
    }
    qtest_memwrite(qts, LLI_ADDR, lli, sizeof(lli));

    qtest_writel(qts, DMA_BASE + CH_LLP, LLI_ADDR);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    g_assert_cmpmem(buf, sizeof(buf), src, sizeof(src));
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + 10 * 64);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                    ==, DST_ADDR + 10 * 64);

    qtest_quit(qts);
}

/* AHB M2M LLI chain with a different transfer width per node:
 * 5 items x 4B, 9 items x 1B, 6 items x 2B (41 bytes total). */
static void test_m2m_lli_mixed_widths(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    struct {
        uint32_t items;
        uint32_t width_enc;
        uint32_t bytes;
        uint8_t base;
    } nodes[3] = {
        { 5, 2, 4, 0x10 },
        { 9, 0, 1, 0x60 },
        { 6, 1, 2, 0xb0 },
    };
    uint32_t lli[3 * 7];
    uint8_t src[5 * 4 + 9 * 1 + 6 * 2], buf[sizeof(src)];
    uint32_t off[3] = { 0 };
    int n, i;

    for (n = 1; n < 3; n++) {
        off[n] = off[n - 1] + nodes[n - 1].items * nodes[n - 1].bytes;
    }
    for (n = 0; n < 3; n++) {
        for (i = 0; i < nodes[n].items * nodes[n].bytes; i++) {
            src[off[n] + i] = nodes[n].base + i;
        }
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    memset(lli, 0, sizeof(lli));
    for (n = 0; n < 3; n++) {
        uint32_t ctllo = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                         CTL_LO_SRC_TR_WIDTH(nodes[n].width_enc) |
                         CTL_LO_DST_TR_WIDTH(nodes[n].width_enc);

        if (n < 2) {
            ctllo |= CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN;
        }
        lli[n * 7 + 0] = SRC_ADDR + off[n];
        lli[n * 7 + 1] = DST_ADDR + off[n];
        lli[n * 7 + 2] = (n < 2) ? LLI_ADDR + (n + 1) * 28 : 0;
        lli[n * 7 + 3] = ctllo;
        lli[n * 7 + 4] = nodes[n].items;
    }
    qtest_memwrite(qts, LLI_ADDR, lli, sizeof(lli));

    qtest_writel(qts, DMA_BASE + CH_LLP, LLI_ADDR);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    for (n = 0; n < 3; n++) {
        uint32_t len = nodes[n].items * nodes[n].bytes;

        qtest_memread(qts, DST_ADDR + off[n], buf, len);
        g_assert_cmpmem(buf, len, src + off[n], len);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + 5 * 4 + 9 * 1 + 6 * 2);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                    ==, DST_ADDR + 5 * 4 + 9 * 1 + 6 * 2);

    qtest_quit(qts);
}

/* AHB M2M on three channels at once (0, 3 and 7): per-channel register
 * banks, independent blocks, single CH_EN write, all three complete. */
static void test_m2m_multichannel(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    static const uint32_t chans[] = { 0, 3, 7 };
    static const uint32_t dst_off[] = { 0x000, 0x400, 0x800 };
    uint32_t src[16], buf[16];
    size_t ci;
    int i;

    for (i = 0; i < 16; i++) {
        src[i] = 0x13579b00u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));

    for (ci = 0; ci < G_N_ELEMENTS(chans); ci++) {
        uint32_t base = AHB_CH_BASE(chans[ci]);
        uint32_t dst = DST_ADDR + dst_off[ci];
        uint32_t items = 16 - chans[ci];   /* different size per channel */

        memset(buf, 0, sizeof(buf));
        qtest_memwrite(qts, dst, buf, items * 4);

        qtest_writel(qts, base + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                     CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2));
        qtest_writel(qts, base + CH_CTL_HI, CTL_HI_BLOCK_TS(items));
        qtest_writel(qts, base + CH_SAR, SRC_ADDR);
        qtest_writel(qts, base + CH_DAR, dst);
    }
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x8989);   /* ch 0, 3, 7 */
    qtest_clock_step_next(qts);

    for (ci = 0; ci < G_N_ELEMENTS(chans); ci++) {
        uint32_t base = AHB_CH_BASE(chans[ci]);
        uint32_t dst = DST_ADDR + dst_off[ci];
        uint32_t items = 16 - chans[ci];

        qtest_memread(qts, dst, buf, items * 4);
        for (i = 0; i < items; i++) {
            g_assert_cmphex(buf[i], ==, src[i]);
        }
        g_assert_cmphex(qtest_readl(qts, base + CH_SAR),
                        ==, SRC_ADDR + items * 4);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 0x89);

    qtest_quit(qts);
}

/* AHB M2P: MSIZE sweep 1/4/8/16/32/64 items per transaction against a
 * 64-item block. The transaction count, SAR progress and completion are
 * checked for every MSIZE. */
static void test_hs_m2p_msize_sweep(void)
{
    static const uint32_t msizes[] = { 0, 1, 2, 3, 4, 5 };
    static const uint32_t items[]   = { 1, 4, 8, 16, 32, 64 };
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[64], buf[1];
    const uint32_t block = 64;
    size_t ci;
    int i;

    for (i = 0; i < 64; i++) {
        src[i] = 0x31410000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    for (ci = 0; ci < G_N_ELEMENTS(msizes); ci++) {
        uint32_t txns, expected = block / items[ci];

        buf[0] = 0;
        qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
        setup_m2p_channel(qts, block, msizes[ci]);

        /* Nothing moved before the first request */
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 1);

        for (txns = 0; txns < expected; txns++) {
            uint32_t moved = (txns + 1) * items[ci];

            qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
            /* The level read on a wired interface stays asserted after
             * the first transaction (SSI ack loop), so the real
             * per-transaction evidence is the data: exactly one MSIZE
             * worth of items per request. */
            qtest_memread(qts, DST_ADDR, buf, 4);
            g_assert_cmphex(buf[0], ==, 0x31410000u + moved - 1);
            g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                            ==, SRC_ADDR + moved * 4);
            qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);
        }

        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                        ==, SRC_ADDR + block * 4);
    }

    qtest_quit(qts);
}

/* AHB M2P width mismatch: 4-byte source items to a 1-byte peripheral
 * FIFO, MSIZE 4. Each transaction moves one 4-byte source item as four
 * 1-byte beats at the fixed FIFO address (last byte of the item wins). */
static void test_hs_m2p_width_mismatch_4to1(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    static const uint32_t src[6] = {
        0x11223344, 0x55667788, 0x99aabbcc,
        0xddeeff00, 0x01020304, 0x05060708,
    };
    static const uint8_t expected[6] = { 0x11, 0x55, 0x99, 0xdd, 0x01, 0x05 };
    uint8_t byte;
    int i;

    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    byte = 0;
    qtest_memwrite(qts, DST_ADDR, &byte, 1);
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* M2P: 4-byte items, 1-byte destination, 4-item bursts, fixed DAR */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(1) |
                 CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(0) |
                 CTL_LO_DEST_MSIZE(1) | CTL_LO_DINC_NOCHANGE);
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(6));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    /* One source item (4 bytes -> 4 one-byte beats) per request */
    for (i = 0; i < 6; i++) {
        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
        g_assert_true(qtest_get_irq(qts, 0));
        qtest_memread(qts, DST_ADDR, &byte, 1);
        g_assert_cmphex(byte, ==, expected[i]);
        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 24);

    qtest_quit(qts);
}

/* AHB M2P: a rapid train of back-to-back request pulses (MSIZE 8,
 * 32-item block = 4 transactions) without any gap. */
static void test_hs_m2p_req_train(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[32], buf[1];
    int i, txns = 0;

    for (i = 0; i < 32; i++) {
        src[i] = 0xabcd0000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_m2p_channel(qts, 32, 2 /* MSIZE 8 */);

    for (i = 0; i < 4; i++) {
        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
        g_assert_true(qtest_get_irq(qts, 0));
        txns++;
        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);
    }
    g_assert_cmphex(txns, ==, 4);

    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0xabcd0000u + 31);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 128);

    qtest_quit(qts);
}

/* AHB M2P: a block of 10 items with MSIZE 8 ends as burst(8) ->
 * single(1) -> early-terminated burst(1): both tail mechanisms in one
 * block, sequential. */
static void test_hs_m2p_single_then_req(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[10], buf[1];
    int i;

    for (i = 0; i < 10; i++) {
        src[i] = 0xeea10000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_m2p_channel(qts, 10, 2 /* MSIZE 8 */);

    /* Burst: 8 items */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0xeea10007u);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* Single Transaction Region: single line moves item 9 */
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0xeea10008u);
    qtest_set_irq_in(qts, dev, "dma-hs-single", 0, 0);

    /* Still in the region: a burst request early-terminates to the
     * remaining single item and completes the block */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0xeea10009u);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 40);

    qtest_quit(qts);
}

/* AHB P2M: MSIZE sweep against a fixed-address source FIFO. Every read
 * of the FIFO returns the same word, so the destination fills with that
 * word and the transaction count matches block/MSIZE. */
static void test_hs_p2m_msize_sweep(void)
{
    static const uint32_t msizes[] = { 0, 1, 2, 3, 4, 5 };
    static const uint32_t items[]   = { 1, 4, 8, 16, 32, 64 };
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[1], buf[2];
    const uint32_t block = 64;
    size_t ci;
    uint32_t txns;

    src[0] = 0x5f5f5f5fu;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    for (ci = 0; ci < G_N_ELEMENTS(msizes); ci++) {
        uint32_t expected = block / items[ci];

        memset(buf, 0, sizeof(buf));
        qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
        setup_p2m_channel(qts, block, msizes[ci]);

        /* Nothing moved before the first request */
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR);

        for (txns = 0; txns < expected; txns++) {
            uint32_t moved = (txns + 1) * items[ci];

            qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
            /* Exactly one MSIZE worth of items per request: the tail
             * word of the just-written span holds the FIFO word and
             * DAR advanced accordingly */
            qtest_memread(qts, DST_ADDR + moved * 4 - 4, buf, 4);
            g_assert_cmphex(buf[0], ==, 0x5f5f5f5fu);
            g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                            ==, DST_ADDR + moved * 4);
            qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);
        }

        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                        ==, DST_ADDR + block * 4);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);
    }

    qtest_quit(qts);
}

/* AHB P2M width mismatch: 1-byte FIFO source to 4-byte memory, MSIZE 8.
 * Each transaction pops 8 one-byte FIFO entries and writes 8 bytes to
 * memory (two 4-byte words, both the repeated FIFO byte). */
static void test_hs_p2m_width_mismatch_1to4(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint8_t src_byte = 0x3c;
    uint32_t buf[4];
    int txns;

    qtest_memwrite(qts, SRC_ADDR, &src_byte, 1);
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* P2M: 1-byte source, 4-byte destination, 8-item bursts, fixed SAR */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(2) |
                 CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(2) |
                 CTL_LO_SRC_MSIZE(2) | CTL_LO_SINC_NOCHANGE);
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(16));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    /* 16 one-byte items = two 8-item transactions = 16 bytes written */
    for (txns = 0; txns < 2; txns++) {
        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
        g_assert_true(qtest_get_irq(qts, 0));
        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);
    }

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    g_assert_cmphex(buf[0], ==, 0x3c3c3c3cu);
    g_assert_cmphex(buf[1], ==, 0x3c3c3c3cu);
    g_assert_cmphex(buf[2], ==, 0x3c3c3c3cu);
    g_assert_cmphex(buf[3], ==, 0x3c3c3c3cu);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR), ==, DST_ADDR + 16);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);

    qtest_quit(qts);
}

/* AXI M2M through a 3-node LLI chain (no handshake: blocks run inline). */
static void test_axi_m2m_lli_chain(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[24], buf[24];
    int n, i;

    for (i = 0; i < 24; i++) {
        src[i] = 0x7788a000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    for (n = 0; n < 3; n++) {
        axi_write_lli(qts, LLI_ADDR + n * 0x40,
                      SRC_ADDR + n * 32, DST_ADDR + n * 32,
                      (n < 2) ? LLI_ADDR + (n + 1) * 0x40 : 0,
                      8, AXI_CTL_LO(0, 0, 2, 2, 0, 0), n == 2);
    }
    axi_start_channel(qts, 0 /* M2M */);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 24; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_INTSTATUS) & 0x2,
                    ==, 0x2);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                    ==, SRC_ADDR + 96);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_DAR),
                    ==, DST_ADDR + 96);

    qtest_quit(qts);
}

/* AXI M2M on channels 0 and 1 concurrently: independent LLIs, one
 * CH_EN write, both complete. */
static void test_axi_m2m_multichannel(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[16], buf[16];
    int ch, i;

    for (i = 0; i < 16; i++) {
        src[i] = 0x4b4b0000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));

    for (ch = 0; ch < 2; ch++) {
        uint64_t lli_addr = LLI_ADDR + ch * 0x1000;
        uint64_t dst = DST_ADDR + ch * 0x1000;

        memset(buf, 0, sizeof(buf));
        qtest_memwrite(qts, dst, buf, sizeof(buf));
        axi_write_lli(qts, lli_addr, SRC_ADDR, dst, 0, 16,
                      AXI_CTL_LO(0, 0, 2, 2, 0, 0), true);
        qtest_writel(qts, AXI_CH_BASE(ch) + AXI_CH_CFG_HI, 0);
        qtest_writel(qts, AXI_CH_BASE(ch) + AXI_CH_LLP, lli_addr);
    }
    qtest_writel(qts, AXI_DMA_BASE + AXI_DMA_CFG, 0x1);
    qtest_writel(qts, AXI_DMA_BASE + AXI_CHEN, 0x303);   /* ch 0 + 1 */
    qtest_clock_step_next(qts);

    for (ch = 0; ch < 2; ch++) {
        uint64_t dst = DST_ADDR + ch * 0x1000;

        qtest_memread(qts, dst, buf, sizeof(buf));
        for (i = 0; i < 16; i++) {
            g_assert_cmphex(buf[i], ==, src[i]);
        }
        g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(ch) + AXI_CH_INTSTATUS)
                        & 0x2, ==, 0x2);
    }
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);

    qtest_quit(qts);
}

/* AXI M2P with a 6-item block and 4-item bursts: a held request drains
 * the block as 4 items + an internally early-terminated 2-item tail.
 * (No peripheral is wired to the AXI handshake lines, so the request
 * level never drops: the bottom half drains the whole block in one go.
 * The stepwise transaction behaviour is covered by the AHB tests.) */
static void test_axi_m2p_early_terminated(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[6], buf[1];
    int i;

    for (i = 0; i < 6; i++) {
        src[i] = 0x9898d000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 6 items, 4 per burst, fixed destination */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 6,
                  AXI_CTL_LO(0, 1, 2, 2, 1, 1), true);
    axi_start_channel(qts, 1 /* M2P */);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));

    /* The tail transaction is clamped to the remaining 2 items: the
     * fixed FIFO address holds the last item of the block */
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x9898d005u);
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_INTSTATUS) & 0x2,
                    ==, 0x2);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                    ==, SRC_ADDR + 24);

    qtest_quit(qts);
}

/* AXI P2M, 6-item block with 4-item bursts: the held burst request
 * drains the block (4 items, then an early-terminated 2-item tail in
 * the Single Transaction Region; the request takes priority over the
 * single line there). The pure single-line path is covered by
 * axi-m2p-single-only. */
static void test_axi_p2m_single_region(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[1], buf[6];
    int i;

    src[0] = 0x3b3b3b3bu;
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 6 items, 4 per burst, fixed source FIFO */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 6,
                  AXI_CTL_LO(1, 0, 2, 2, 1, 1), true);
    axi_start_channel(qts, 2 /* P2M */);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 6; i++) {
        g_assert_cmphex(buf[i], ==, 0x3b3b3b3bu);
    }
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_DAR),
                    ==, DST_ADDR + 24);

    qtest_quit(qts);
}

/* AXI M2P: MSIZE sweep 1/4/8/16 against a 30-item block (forcing an
 * early-terminated tail for every MSIZE). The held request drains the
 * block; completion data and SAR progress are checked per MSIZE. */
static void test_axi_m2p_msize_sweep(void)
{
    static const uint32_t msizes[] = { 0, 1, 2, 3 };
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[30], buf[1];
    const uint32_t block = 30;
    size_t ci;
    int i;

    for (i = 0; i < 30; i++) {
        src[i] = 0x10106000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    for (ci = 0; ci < G_N_ELEMENTS(msizes); ci++) {
        buf[0] = 0;
        qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
        axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, block,
                      AXI_CTL_LO(0, 1, 2, 2, msizes[ci], msizes[ci]), true);
        axi_start_channel(qts, 1 /* M2P */);

        /* Enabled but no request yet: nothing moved */
        g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                        ==, SRC_ADDR);
        qtest_memread(qts, DST_ADDR, buf, 4);
        g_assert_cmphex(buf[0], ==, 0);

        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
        g_assert_true(qtest_get_irq(qts, 0));
        qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

        qtest_memread(qts, DST_ADDR, buf, 4);
        g_assert_cmphex(buf[0], ==, 0x10106000u + block - 1);
        g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff,
                        ==, 0);
        g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                        ==, SRC_ADDR + block * 4);
    }

    qtest_quit(qts);
}

/* End-to-end M2P through the wired SSI handshake with a sweep of TX
 * watermark levels: the request threshold moves, the DMA block must
 * still drain completely for every level. */
static void test_ssi_m2p_watermark_sweep(void)
{
    static const uint32_t tdlr[] = { 0, 4, 8, 15 };
    size_t ci;

    for (ci = 0; ci < G_N_ELEMENTS(tdlr); ci++) {
        QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
        uint32_t src[8];
        int i;

        for (i = 0; i < 8; i++) {
            src[i] = 0x5a5a5a00u + i;
        }
        qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));

        /* DMA: M2P iface 0, 32 items of 1 byte, 8 per burst */
        qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
        qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(1) |
                     CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(0) |
                     CTL_LO_DEST_MSIZE(2) | CTL_LO_DINC_NOCHANGE);
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(32));
        qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
        qtest_writel(qts, DMA_BASE + CH_DAR, FWSPI_BASE + SSI_DR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_writel(qts, FWSPI_BASE + SSI_DMATDLR, tdlr[ci]);
        qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_TO);
        qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
        qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
        qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
        /* TDMAE raises the first request: enable it last so the DMA's
         * pushes happen with the SSI already enabled */
        qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_TDMAE);

        g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_TXFLR), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                        ==, SRC_ADDR + 32);

        qtest_quit(qts);
    }
}

/* End-to-end P2M through the wired SSI handshake with a sweep of RX
 * watermark levels (thresholds 1/5/8): the DMA must drain the RX FIFO
 * completely for every level. */
static void test_ssi_p2m_watermark_sweep(void)
{
    static const uint32_t rdlr[] = { 0, 7 };
    size_t ci;

    for (ci = 0; ci < G_N_ELEMENTS(rdlr); ci++) {
        QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");

        /* DMA: P2M iface 1, 16 items of 1 byte, 8 per burst */
        qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
        qtest_writel(qts, DMA_BASE + CH_CFG_HI, 1u << 7);
        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(2) |
                     CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(2) |
                     CTL_LO_SRC_MSIZE(2) | CTL_LO_SINC_NOCHANGE);
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(16));
        qtest_writel(qts, DMA_BASE + CH_SAR, FWSPI_BASE + SSI_DR);
        qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_writel(qts, FWSPI_BASE + SSI_DMARDLR, rdlr[ci]);
        qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_RDMAE);
        qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_RO);
        qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, 15);
        qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
        qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
        qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);

        /* Kick: 16 frames shift into the RX FIFO */
        qtest_writel(qts, FWSPI_BASE + SSI_DR, 0x9f);

        g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_RXFLR), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                        ==, DST_ADDR + 16);

        qtest_quit(qts);
    }
}

/* AHB M2P: CH_SUSP pauses a handshake-driven channel between
 * transactions (a pending request must not be serviced) and CH_SUSP
 * clear resumes it in place. */
static void test_hs_m2p_suspend_resume(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[16], buf[1];
    int i;

    for (i = 0; i < 16; i++) {
        src[i] = 0x5a5a9000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    setup_m2p_channel(qts, 16, 1 /* MSIZE 4 */);

    /* First burst: 4 items */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x5a5a9003u);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* Suspend via ChEnReg: CH_SUSP_WE | CH_SUSP for channel 0 */
    qtest_writel(qts, DMA_BASE + DMA_CHEN, (1u << 24) | (1u << 16));
    /* CFG_LO.CH_SUSP reflects the suspended state */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_CFG_LO) &
                    (1u << 8), ==, (1u << 8));

    /* A request while suspended must NOT be serviced: the FIFO word and
     * the source address must not advance (qtest_get_irq cannot reliably
     * read a deasserted level on named lines, so assert on data). */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x5a5a9003u);   /* unchanged */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 16);
    /* Still enabled, just suspended */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 1);

    /* Resume: CH_SUSP_WE with CH_SUSP cleared; the still-asserted
     * request is now serviced */
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 1u << 24);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_CFG_LO) &
                    (1u << 8), ==, 0);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x5a5a9007u);

    /* Suspend again, through the databook path: CFGx.CH_SUSP (bit 8) */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 1u << 8);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x5a5a9007u);   /* still unchanged */
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 32);

    /* Clear CFGx.CH_SUSP: the pending request is serviced in place */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x5a5a900bu);

    /* Finish the block with request pulses (16 items total) */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x5a5a900fu);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR + 64);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* AHB M2P: MSIZE larger than the internal buffer (128 items of 4 bytes
 * = 512 bytes) is still ONE transaction: a single request completes the
 * whole block and the ack is asserted once. */
static void test_hs_m2p_large_msize_single_txn(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_dma_device(qts);
    uint32_t src[128], buf[1];
    int i;

    for (i = 0; i < 128; i++) {
        src[i] = 0x81818000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 128 items, 128 per burst (enc 6 = 128): one transaction moves the
     * whole block even though it exceeds the 256-byte internal buffer */
    setup_m2p_channel(qts, 128, 6);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x81818000u + 127);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + 128 * 4);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* AXI: CHx_STATUS completed-block-transfer-size accumulates the whole
 * block (512 items) even when the internal buffer splits the transfer. */
static void test_axi_status_block_size_accumulated(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[512], buf[1];
    int i;

    for (i = 0; i < 512; i++) {
        src[i] = 0x10100000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* 512 items, 512 per burst (enc 8): 2048 bytes in one transaction */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 512,
                  AXI_CTL_LO(0, 1, 2, 2, 8, 8), true);
    axi_start_channel(qts, 1 /* M2P */);

    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* The counter covers the whole block and the data really moved */
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_STATUS) & 0x3FFFFF,
                    ==, 512);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x10100000u + 511);
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                    ==, SRC_ADDR + 512 * 4);

    /* Second, shorter block: the counter resets on channel enable, it
     * must not accumulate across blocks */
    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 4,
                  AXI_CTL_LO(0, 1, 2, 2, 1, 1), true);
    axi_start_channel(qts, 1 /* M2P */);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_STATUS) & 0x3FFFFF,
                    ==, 4);

    qtest_quit(qts);
}

/* SRC_PER/DEST_PER field writes wider than the configured handshake
 * interface count are truncated to the field width (hardware
 * behaviour): with num-hs-if=8 the field is 3 bits wide, so 15 -> 7
 * and 9 -> 1 on both controllers. */
static void test_hs_per_field_truncation(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");

    /* AHB: SRC_PER bits 10:7, DEST_PER bits 14:11 in CFG_HI */
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, (15u << 7) | (9u << 11));
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_CFG_HI),
                    ==, (7u << 7) | (1u << 11));

    /* AXI: same fields in the high half of CH_CFG (SRC_PER bits 39:32
     * = shift 7, DEST_PER bits 47:44 = shift 12). The high half also
     * holds other fields written by the same value, so extract just the
     * SRC_PER/DEST_PER fields for the check */
    {
        uint32_t r;

        qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_CFG_HI,
                     (15u << 7) | (9u << 12));
        r = qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_CFG_HI);
        g_assert_cmphex((r >> 7) & 0xF, ==, 7);
        g_assert_cmphex((r >> 12) & 0xF, ==, 1);
    }

    qtest_quit(qts);
}

/* AXI register-programmed (LLP == 0) M2P with hardware handshaking:
 * the channel enters the handshake wait state and progresses request
 * by request (this path used to stall forever). */
static void test_axi_llp0_m2p_hw_handshake(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[8], buf[1];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0x7a7a1000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    /* Register-programmed: M2P (TT_FC 1), hw handshake iface 0, 8 items
     * of 4 bytes, 4 per burst, fixed DAR */
    qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_CFG_HI, 1 /* M2P */);
    qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_SAR, SRC_ADDR);
    qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_DAR, DST_ADDR);
    qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_BLOCK_TS, 7); /* 8 items */
    qtest_writel(qts, AXI_CH_BASE(0) + AXI_CH_CTL_LO,
                 AXI_CTL_LO(0, 1, 2, 2, 1, 1));
    qtest_writel(qts, AXI_DMA_BASE + AXI_DMA_CFG, 0x1);
    qtest_writel(qts, AXI_DMA_BASE + AXI_CHEN, (1u << 8) | 1u);
    qtest_clock_step_next(qts);

    /* Waiting for handshake requests: nothing moved */
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 1);

    /* A held request (no peripheral wired to drop it) drains the whole
     * block: previously this path stalled forever */
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    g_assert_true(qtest_get_irq(qts, 0));
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x7a7a1007u);
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    g_assert_cmphex(qtest_readl(qts, AXI_CH_BASE(0) + AXI_CH_SAR),
                    ==, SRC_ADDR + 32);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    qtest_quit(qts);
}

/* A memory error in the middle of an AHB LLI chain stops the chain:
 * the second block must not run and no completion may be reported. */
static void test_m2m_lli_midchain_error(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t lli[14], buf[4] = { 0 };
    uint32_t ctllo = CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                     CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2);

    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    /* LLI 1: unmapped source (0xd0000000, just above the 256M DRAM
     * window at 0xc0000000); LLI 2: valid block that must NOT run */
    memset(lli, 0, sizeof(lli));
    lli[0] = 0xd0000000u;
    lli[1] = DST_ADDR;
    lli[2] = LLI_ADDR + 28;
    lli[3] = ctllo | CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN;
    lli[4] = 8;
    lli[7] = SRC_ADDR;
    lli[8] = DST_ADDR + 32;
    lli[9] = 0;
    lli[10] = ctllo;
    lli[11] = 8;
    qtest_memwrite(qts, LLI_ADDR, lli, sizeof(lli));

    qtest_writel(qts, DMA_BASE + CH_LLP, LLI_ADDR);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_ERR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_BLOCK), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    /* The second block must not have run */
    qtest_memread(qts, DST_ADDR + 32, buf, 16);
    g_assert_cmphex(buf[0], ==, 0);

    qtest_quit(qts);
}

/* AXI CH_SUSP pauses a handshake channel (a held request must not be
 * serviced) and resumes in place; CH_ABORT stops the channel
 * immediately and clears the suspend flag. */
static void test_axi_suspend_resume_abort(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    g_autofree char *dev = find_axi_dma_device(qts);
    uint32_t src[8], buf[1];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0x45453000u + i;
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    buf[0] = 0;
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));
    qtest_irq_intercept_out_named(qts, dev, "dma-hs-ack");

    axi_write_lli(qts, LLI_ADDR, SRC_ADDR, DST_ADDR, 0, 8,
                  AXI_CTL_LO(0, 1, 2, 2, 1, 1), true);
    axi_start_channel(qts, 1 /* M2P */);

    /* Suspend before any request */
    qtest_writel(qts, AXI_DMA_BASE + AXI_CHEN, (1u << 24) | (1u << 16));
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 1);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0);   /* not serviced while suspended */

    /* Resume: the still-asserted request drains the whole block */
    qtest_writel(qts, AXI_DMA_BASE + AXI_CHEN, 1u << 24);
    qtest_memread(qts, DST_ADDR, buf, 4);
    g_assert_cmphex(buf[0], ==, 0x45453007u);
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);
    qtest_set_irq_in(qts, dev, "dma-hs-req", 0, 0);

    /* Restart and abort: CH_ABORT_WE | CH_ABORT (bits 47:32) */
    axi_start_channel(qts, 1 /* M2P */);
    qtest_writeq(qts, AXI_DMA_BASE + AXI_CHEN, (1ull << 40) | (1ull << 32));
    g_assert_cmphex(qtest_readl(qts, AXI_DMA_BASE + AXI_CHEN) & 0xff, ==, 0);

    qtest_quit(qts);
}


/* ---- Extended SPI (SSI) and M2M coverage ---- */

/* End-to-end M2P through the wired SSI handshake for a sweep of
 * lengths, including tails that leave the burst boundary and the
 * PIO/DMA switchover sizes. */
static void test_ssi_m2p_length_sweep(void)
{
    static const uint32_t lens[] = {
        16, 17, 32, 33, 64, 65, 128, 129, 256, 257,
    };
    size_t ci;

    for (ci = 0; ci < G_N_ELEMENTS(lens); ci++) {
        QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
        uint32_t len = lens[ci];
        uint8_t *src = g_malloc0(len);
        uint32_t i;

        for (i = 0; i < len; i++) {
            src[i] = (uint8_t)(i * 13 + 7);
        }
        qtest_memwrite(qts, SRC_ADDR, src, len);

        /* DMA: M2P iface 0, len items of 1 byte, 8 per burst */
        qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
        qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(1) |
                     CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(0) |
                     CTL_LO_DEST_MSIZE(2) | CTL_LO_DINC_NOCHANGE);
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(len));
        qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
        qtest_writel(qts, DMA_BASE + CH_DAR, FWSPI_BASE + SSI_DR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_writel(qts, FWSPI_BASE + SSI_DMATDLR, 7);
        qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_TO);
        qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
        qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
        qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
        /* TDMAE raises the first request: enable it last so the DMA's
         * pushes happen with the SSI already enabled */
        qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_TDMAE);

        g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_TXFLR), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                        ==, SRC_ADDR + len);

        g_free(src);
        qtest_quit(qts);
    }
}

/* End-to-end P2M through the wired SSI handshake for a sweep of
 * lengths; the RX FIFO (256 deep) fills under backpressure while the
 * DMA drains it. */
static void test_ssi_p2m_length_sweep(void)
{
    static const uint32_t lens[] = {
        16, 17, 32, 33, 64, 65, 128, 129, 256, 257,
    };
    size_t ci;

    for (ci = 0; ci < G_N_ELEMENTS(lens); ci++) {
        QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
        uint32_t len = lens[ci];

        /* DMA: P2M iface 1, len items of 1 byte, 8 per burst */
        qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
        qtest_writel(qts, DMA_BASE + CH_CFG_HI, 1u << 7);
        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(2) |
                     CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(2) |
                     CTL_LO_SRC_MSIZE(2) | CTL_LO_SINC_NOCHANGE);
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(len));
        qtest_writel(qts, DMA_BASE + CH_SAR, FWSPI_BASE + SSI_DR);
        qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_writel(qts, FWSPI_BASE + SSI_DMARDLR, 7);
        qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_RDMAE);
        qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_RO);
        qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, len - 1);
        qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
        qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
        qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);

        /* Kick: len frames shift into the RX FIFO */
        qtest_writel(qts, FWSPI_BASE + SSI_DR, 0x9f);

        g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_RXFLR), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_DAR),
                        ==, DST_ADDR + len);

        qtest_quit(qts);
    }
}

/* M2P with the SSI in transmit/receive loopback (SRL): the bytes the
 * DMA pushes into the TX FIFO come back into the RX FIFO and are read
 * back byte-exact. */
static void test_ssi_m2p_loopback_payload(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint8_t src[16], rx[16];
    int i;

    for (i = 0; i < 16; i++) {
        src[i] = (uint8_t)(i * 29 + 3);
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));

    /* DMA: M2P iface 0, 16 items of 1 byte, 8 per burst */
    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(1) |
                 CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(0) |
                 CTL_LO_DEST_MSIZE(2) | CTL_LO_DINC_NOCHANGE);
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(16));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, FWSPI_BASE + SSI_DR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    /* SSI: TR + SRL loopback, TX watermark 7 */
    qtest_writel(qts, FWSPI_BASE + SSI_DMATDLR, 7);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_TR_SRL);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR1, 15);
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
    /* TDMAE raises the first request: enable it last so the DMA's
     * pushes happen with the SSI already enabled */
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_TDMAE);

    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);

    /* The looped-back bytes land in the RX FIFO: drain and compare */
    g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_RXFLR), ==, 16);
    for (i = 0; i < 16; i++) {
        rx[i] = qtest_readl(qts, FWSPI_BASE + SSI_DR) & 0xff;
    }
    g_assert_cmpmem(rx, sizeof(rx), src, sizeof(src));

    qtest_quit(qts);
}

/* M2P through the SSI with a sweep of DEST_MSIZE (4/8/16 one-byte
 * items per burst transaction). */
static void test_ssi_m2p_msize_sweep(void)
{
    static const uint32_t msizes[] = { 1, 2, 3 };  /* 4 / 8 / 16 items */
    size_t ci;

    for (ci = 0; ci < G_N_ELEMENTS(msizes); ci++) {
        QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
        uint8_t src[32];
        int i;

        for (i = 0; i < 32; i++) {
            src[i] = (uint8_t)(i * 5 + 1);
        }
        qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));

        qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
        qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(1) |
                     CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(0) |
                     CTL_LO_DEST_MSIZE(msizes[ci]) | CTL_LO_DINC_NOCHANGE);
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(32));
        qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
        qtest_writel(qts, DMA_BASE + CH_DAR, FWSPI_BASE + SSI_DR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_writel(qts, FWSPI_BASE + SSI_DMATDLR, 7);
        qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_TO);
        qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
        qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
        qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
        /* TDMAE raises the first request: enable it last so the DMA's
         * pushes happen with the SSI already enabled */
        qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_TDMAE);

        g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_TXFLR), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                        ==, SRC_ADDR + 32);

        qtest_quit(qts);
    }
}

/* AHB M2P through the SSI with a two-node LLI chain (16 + 16 bytes):
 * the handshake engine advances to the next LLI after the first block
 * and drains both. */
static void test_ssi_m2p_lli_chain(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t lli[14];
    uint32_t ctllo;
    int i;

    memset(lli, 0, sizeof(lli));
    ctllo = CTL_LO_INT_EN | CTL_LO_TT_FC(1) /* M2P */ |
            CTL_LO_SRC_TR_WIDTH(0) | CTL_LO_DST_TR_WIDTH(0) |
            CTL_LO_DEST_MSIZE(2) | CTL_LO_DINC_NOCHANGE;
    lli[0] = SRC_ADDR;                 /* LLI 1: SAR */
    lli[1] = FWSPI_BASE + SSI_DR;      /* LLI 1: DAR (FIFO) */
    lli[2] = LLI_ADDR + 28;            /* LLI 1: LLP */
    lli[3] = ctllo | CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN;
    lli[4] = 16;                       /* LLI 1: BLOCK_TS */
    lli[7] = SRC_ADDR + 16;            /* LLI 2: SAR */
    lli[8] = FWSPI_BASE + SSI_DR;      /* LLI 2: DAR */
    lli[9] = 0;
    lli[10] = ctllo;
    lli[11] = 16;
    qtest_memwrite(qts, LLI_ADDR, lli, sizeof(lli));

    qtest_writel(qts, DMA_BASE + CH_CFG_LO, 0);
    qtest_writel(qts, DMA_BASE + CH_CFG_HI, 0);
    qtest_writel(qts, DMA_BASE + CH_LLP, LLI_ADDR);
    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_LLP_SRC_EN | CTL_LO_LLP_DST_EN);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    qtest_writel(qts, FWSPI_BASE + SSI_DMATDLR, 7);
    qtest_writel(qts, FWSPI_BASE + SSI_CTRLR0, CTRLR0_TO);
    qtest_writel(qts, FWSPI_BASE + SSI_BAUDR, 2);
    qtest_writel(qts, FWSPI_BASE + SSI_SER, 1);
    qtest_writel(qts, FWSPI_BASE + SSI_SSIENR, 1);
    /* TDMAE raises the first request: enable it last so the DMA's
     * pushes happen with the SSI already enabled */
    qtest_writel(qts, FWSPI_BASE + SSI_DMACR, DMACR_TDMAE);

    g_assert_cmphex(qtest_readl(qts, FWSPI_BASE + SSI_TXFLR), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_BLOCK), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 1);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + 32);
    (void)i;

    qtest_quit(qts);
}

/* M2M blocks around the internal 256-byte buffer boundary: 64 items
 * (exactly 256 bytes), 65 (260) and 66 (264) must all copy
 * byte-exact. */
static void test_m2m_block_crossing_fifo(void)
{
    static const uint32_t items[] = { 64, 65, 66 };
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    size_t ci;
    uint32_t i;

    for (ci = 0; ci < G_N_ELEMENTS(items); ci++) {
        uint32_t total = items[ci] * 4;
        uint8_t *src = g_malloc(total);
        uint8_t *buf = g_malloc(total);

        for (i = 0; i < total; i++) {
            src[i] = (uint8_t)(i * 3 + 11);
        }
        qtest_memwrite(qts, SRC_ADDR, src, total);
        memset(buf, 0, total);
        qtest_memwrite(qts, DST_ADDR, buf, total);

        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                     CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2));
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(items[ci]));
        qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
        qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_memread(qts, DST_ADDR, buf, total);
        g_assert_cmpmem(buf, total, src, total);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                        ==, SRC_ADDR + total);

        g_free(src);
        g_free(buf);
    }

    qtest_quit(qts);
}

/* M2M with a decrementing source address: the block is read at the
 * initial (high) SAR and SAR then steps down by the transaction size. */
static void test_m2m_sinc_decrement(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[8], buf[8];
    int i;

    for (i = 0; i < 8; i++) {
        src[i] = 0x5e5e8000u + i;
    }
    /* The model reads at the initial (high) SAR and steps down after
     * the transaction: the data must live at the initial SAR */
    qtest_memwrite(qts, SRC_ADDR + 32, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                 CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2) |
                 CTL_LO_SINC_DEC);
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(8));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR + 32);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    for (i = 0; i < 8; i++) {
        g_assert_cmphex(buf[i], ==, src[i]);
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR), ==, SRC_ADDR);

    qtest_quit(qts);
}

/* M2M on all 8 channels at once, each with its own block and pattern. */
static void test_m2m_all_channels(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[8], buf[8];
    int ch, i;

    for (ch = 0; ch < 8; ch++) {
        uint32_t base = AHB_CH_BASE(ch);
        uint32_t src_region = SRC_ADDR + ch * 0x1000;
        uint32_t dst = DST_ADDR + ch * 0x1000;
        uint32_t items = 8;

        for (i = 0; i < 8; i++) {
            src[i] = 0xaa000000u + (ch << 8) + i;
        }
        qtest_memwrite(qts, src_region, src, sizeof(src));
        memset(buf, 0, sizeof(buf));
        qtest_memwrite(qts, dst, buf, sizeof(buf));

        qtest_writel(qts, base + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                     CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2));
        qtest_writel(qts, base + CH_CTL_HI, CTL_HI_BLOCK_TS(items));
        qtest_writel(qts, base + CH_SAR, src_region);
        qtest_writel(qts, base + CH_DAR, dst);
    }
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0xFFFF);
    qtest_clock_step_next(qts);

    for (ch = 0; ch < 8; ch++) {
        uint32_t dst = DST_ADDR + ch * 0x1000;

        qtest_memread(qts, dst, buf, sizeof(buf));
        for (i = 0; i < 8; i++) {
            g_assert_cmphex(buf[i], ==, 0xaa000000u + (ch << 8) + i);
        }
    }
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_RAW_TFR), ==, 0xFF);

    qtest_quit(qts);
}

/* Reuse one channel for three sequential blocks: reprogram, re-enable,
 * verify each block independently. */
static void test_m2m_reuse_channel(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint32_t src[16], buf[16];
    int round, i;

    for (round = 0; round < 3; round++) {
        uint32_t items = 8 + round * 4;

        for (i = 0; i < items; i++) {
            src[i] = 0x60000000u + (round << 12) + i;
        }
        qtest_memwrite(qts, SRC_ADDR, src, items * 4);
        memset(buf, 0, sizeof(buf));
        qtest_memwrite(qts, DST_ADDR, buf, items * 4);

        qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                     CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                     CTL_LO_SRC_TR_WIDTH(2) | CTL_LO_DST_TR_WIDTH(2));
        qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(items));
        qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
        qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
        qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
        qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
        qtest_clock_step_next(qts);

        qtest_memread(qts, DST_ADDR, buf, items * 4);
        for (i = 0; i < items; i++) {
            g_assert_cmphex(buf[i], ==, 0x60000000u + (round << 12) + i);
        }
        g_assert_cmphex(qtest_readl(qts, DMA_BASE + DMA_CHEN), ==, 0);
    }

    qtest_quit(qts);
}

/* M2M with 2-byte items and an odd item count, byte-exact. */
static void test_m2m_width2_odd(void)
{
    QTestState *qts = qtest_init("-M linkedsemi_c -m 256M");
    uint8_t src[2 * 33], buf[2 * 33];
    uint32_t i;

    for (i = 0; i < sizeof(src); i++) {
        src[i] = (uint8_t)(i * 11 + 5);
    }
    qtest_memwrite(qts, SRC_ADDR, src, sizeof(src));
    memset(buf, 0, sizeof(buf));
    qtest_memwrite(qts, DST_ADDR, buf, sizeof(buf));

    qtest_writel(qts, DMA_BASE + CH_CTL_LO,
                 CTL_LO_INT_EN | CTL_LO_TT_FC(0) |
                 CTL_LO_SRC_TR_WIDTH(1) | CTL_LO_DST_TR_WIDTH(1));
    qtest_writel(qts, DMA_BASE + CH_CTL_HI, CTL_HI_BLOCK_TS(33));
    qtest_writel(qts, DMA_BASE + CH_SAR, SRC_ADDR);
    qtest_writel(qts, DMA_BASE + CH_DAR, DST_ADDR);
    qtest_writel(qts, DMA_BASE + DMA_CFG, 1);
    qtest_writel(qts, DMA_BASE + DMA_CHEN, 0x101);
    qtest_clock_step_next(qts);

    qtest_memread(qts, DST_ADDR, buf, sizeof(buf));
    g_assert_cmpmem(buf, sizeof(buf), src, sizeof(src));
    g_assert_cmphex(qtest_readl(qts, DMA_BASE + CH_SAR),
                    ==, SRC_ADDR + sizeof(src));

    qtest_quit(qts);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    qtest_add_func("dw-dma-hs/m2p-burst", test_hs_m2p_burst);
    qtest_add_func("dw-dma-hs/m2p-single-region", test_hs_m2p_single_region);
    qtest_add_func("dw-dma-hs/m2p-early-terminated",
                   test_hs_m2p_early_terminated);
    qtest_add_func("dw-dma-hs/p2m-burst", test_hs_p2m_burst);
    qtest_add_func("dw-dma-hs/p2m-single-region", test_hs_p2m_single_region);
    qtest_add_func("dw-dma-hs/p2m-early-terminated",
                   test_hs_p2m_early_terminated);
    qtest_add_func("dw-dma-hs/m2m-block", test_m2m_block);
    qtest_add_func("dw-dma-hs/m2m-lli-chain", test_m2m_lli_chain);
    qtest_add_func("dw-dma-hs/ssi-p2m-dma", test_ssi_p2m_dma);
    qtest_add_func("dw-dma-hs/ssi-m2p-dma", test_ssi_m2p_dma);
    /* Boundary conditions */
    qtest_add_func("dw-dma-hs/m2m-single-item", test_m2m_single_item);
    qtest_add_func("dw-dma-hs/m2m-max-block", test_m2m_max_block);
    qtest_add_func("dw-dma-hs/m2m-width1-odd", test_m2m_width1_odd);
    qtest_add_func("dw-dma-hs/m2m-lli-3blocks", test_m2m_lli_3blocks);
    qtest_add_func("dw-dma-hs/m2m-stale-llp", test_m2m_stale_llp);
    qtest_add_func("dw-dma-hs/m2p-single-from-start", test_hs_m2p_single_from_start);
    qtest_add_func("dw-dma-hs/m2p-boundary", test_hs_m2p_boundary);
    qtest_add_func("dw-dma-hs/m2p-req-before-enable", test_hs_m2p_req_before_enable);
    qtest_add_func("dw-dma-hs/m2p-req-drop-mid-block", test_hs_m2p_req_drop_mid_block);
    qtest_add_func("dw-dma-hs/p2m-single-from-start", test_hs_p2m_single_from_start);
    qtest_add_func("dw-dma-hs/p2m-boundary", test_hs_p2m_boundary);
    qtest_add_func("dw-dma-hs/p2m-req-before-enable", test_hs_p2m_req_before_enable);
    qtest_add_func("dw-dma-hs/m2p-iface7", test_hs_m2p_iface7);
    /* AXI DMA M2P/P2M hardware handshaking */
    qtest_add_func("dw-dma-hs/axi-m2p-burst", test_axi_m2p_burst);
    qtest_add_func("dw-dma-hs/axi-p2m-burst", test_axi_p2m_burst);
    qtest_add_func("dw-dma-hs/axi-m2p-single-only", test_axi_m2p_single_only);
    qtest_add_func("dw-dma-hs/axi-m2p-lli-chain", test_axi_m2p_lli_chain);
    /* Extended scenario coverage */
    qtest_add_func("dw-dma-hs/m2m-width-sweep", test_m2m_width_sweep);
    qtest_add_func("dw-dma-hs/m2m-dinc-decrement", test_m2m_dinc_decrement);
    qtest_add_func("dw-dma-hs/m2m-lli-10blocks", test_m2m_lli_10blocks);
    qtest_add_func("dw-dma-hs/m2m-lli-mixed-widths", test_m2m_lli_mixed_widths);
    qtest_add_func("dw-dma-hs/m2m-multichannel", test_m2m_multichannel);
    qtest_add_func("dw-dma-hs/m2p-msize-sweep", test_hs_m2p_msize_sweep);
    qtest_add_func("dw-dma-hs/m2p-width-mismatch-4to1",
                   test_hs_m2p_width_mismatch_4to1);
    qtest_add_func("dw-dma-hs/m2p-req-train", test_hs_m2p_req_train);
    qtest_add_func("dw-dma-hs/m2p-single-then-req", test_hs_m2p_single_then_req);
    qtest_add_func("dw-dma-hs/m2p-suspend-resume", test_hs_m2p_suspend_resume);
    qtest_add_func("dw-dma-hs/m2p-large-msize-single-txn",
                   test_hs_m2p_large_msize_single_txn);
    qtest_add_func("dw-dma-hs/p2m-msize-sweep", test_hs_p2m_msize_sweep);
    qtest_add_func("dw-dma-hs/p2m-width-mismatch-1to4",
                   test_hs_p2m_width_mismatch_1to4);
    qtest_add_func("dw-dma-hs/axi-m2m-lli-chain", test_axi_m2m_lli_chain);
    qtest_add_func("dw-dma-hs/axi-m2m-multichannel", test_axi_m2m_multichannel);
    qtest_add_func("dw-dma-hs/axi-m2p-early-terminated",
                   test_axi_m2p_early_terminated);
    qtest_add_func("dw-dma-hs/axi-p2m-single-region",
                   test_axi_p2m_single_region);
    qtest_add_func("dw-dma-hs/axi-m2p-msize-sweep", test_axi_m2p_msize_sweep);
    qtest_add_func("dw-dma-hs/axi-status-block-size-accumulated",
                   test_axi_status_block_size_accumulated);
    qtest_add_func("dw-dma-hs/ssi-m2p-watermark-sweep",
                   test_ssi_m2p_watermark_sweep);
    qtest_add_func("dw-dma-hs/ssi-p2m-watermark-sweep",
                   test_ssi_p2m_watermark_sweep);
    /* Review-round additions */
    qtest_add_func("dw-dma-hs/per-field-truncation",
                   test_hs_per_field_truncation);
    qtest_add_func("dw-dma-hs/axi-llp0-m2p-hw-handshake",
                   test_axi_llp0_m2p_hw_handshake);
    qtest_add_func("dw-dma-hs/m2m-lli-midchain-error",
                   test_m2m_lli_midchain_error);
    qtest_add_func("dw-dma-hs/axi-suspend-resume-abort",
                   test_axi_suspend_resume_abort);
    /* Extended SPI (SSI) and M2M coverage */
    qtest_add_func("dw-dma-hs/ssi-m2p-length-sweep",
                   test_ssi_m2p_length_sweep);
    qtest_add_func("dw-dma-hs/ssi-p2m-length-sweep",
                   test_ssi_p2m_length_sweep);
    qtest_add_func("dw-dma-hs/ssi-m2p-loopback-payload",
                   test_ssi_m2p_loopback_payload);
    qtest_add_func("dw-dma-hs/ssi-m2p-msize-sweep", test_ssi_m2p_msize_sweep);
    qtest_add_func("dw-dma-hs/ssi-m2p-lli-chain", test_ssi_m2p_lli_chain);
    qtest_add_func("dw-dma-hs/m2m-block-crossing-fifo",
                   test_m2m_block_crossing_fifo);
    qtest_add_func("dw-dma-hs/m2m-sinc-decrement", test_m2m_sinc_decrement);
    qtest_add_func("dw-dma-hs/m2m-all-channels", test_m2m_all_channels);
    qtest_add_func("dw-dma-hs/m2m-reuse-channel", test_m2m_reuse_channel);
    qtest_add_func("dw-dma-hs/m2m-width2-odd", test_m2m_width2_odd);
    return g_test_run();
}

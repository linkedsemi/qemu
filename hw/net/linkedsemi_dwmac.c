/*
 * Linkedsemi Synopsys DesignWare MAC (GMAC4/5.x) emulation
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, see <http://www.gnu.org/licenses/>.
 *
 * The model exposes a GMAC 5.20 compatible register map (MAC/MTL/DMA),
 * a single DMA channel with a single TX and RX descriptor ring in ring
 * mode (16-byte normal descriptors), an optional clause 22 MDIO bus
 * with an internal gigabit PHY, and a QEMU net backend.
 */

#include "qemu/osdep.h"
#include "qemu/bitops.h"
#include "qemu/main-loop.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qapi/error.h"
#include "hw/irq.h"
#include "hw/qdev-properties.h"
#include "hw/net/linkedsemi_dwmac.h"
#include "hw/net/mii.h"
#include "migration/vmstate.h"
#include "net/eth.h"
#include "net/net.h"
#include "sysemu/dma.h"

/* Register offsets, GMAC4/5.x layout. */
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
#define R_MMC_BASE              0x0700
#define R_PTP_BASE              0x0b00
#define R_MTL_BASE              0x0c00
#define R_MTL_INT_STATUS        0x0c20
#define R_MTL_INT_EN            0x0c24
#define R_DMA_MODE              0x1000
#define R_DMA_SYSBUS_MODE       0x1004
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
#define R_DMA_BLOCK_END         0x1200

/* Array index of a register offset. */
#define RIDX(off)               ((off) >> 2)

/* MAC_CONFIG */
#define MAC_CONFIG_RE           BIT(0)
#define MAC_CONFIG_TE           BIT(1)

/* MAC_FRAME_FILTER */
#define MAC_FILTER_PR           BIT(0)

/* GMAC_ADDR0_HIGH */
#define MAC_ADDR_HI_AE          BIT(31)

/* MII_ADDR */
#define MII_ADDR_GBUSY          BIT(0)
#define MII_ADDR_C45E           BIT(1)
#define MII_ADDR_GOC_MASK       (0x3u << 2)
#define MII_ADDR_GOC_SHIFT      2
#define MII_ADDR_GR_MASK        (0x1fu << 16)
#define MII_ADDR_GR_SHIFT       16
#define MII_ADDR_PA_MASK        (0x1fu << 21)
#define MII_ADDR_PA_SHIFT       21
#define MII_GOC_WRITE           0x1
#define MII_GOC_READ            0x3

/* DMA_MODE */
#define DMA_MODE_SWR            BIT(0)

/*
 * DMA start bits.  Both are BIT(0) of different registers: ST in
 * DMA_CH0_TX_CONTROL (0x1104), SR in DMA_CH0_RX_CONTROL (0x1108).
 * DMA_CH0_CONTROL (0x1100) has no start bit.
 */
#define DMA_CONTROL_ST          BIT(0)
#define DMA_CONTROL_SR          BIT(0)

/* DMA_CH0_RX_CONTROL */
#define DMA_RBSZ_MASK           0x00007ffeu
#define DMA_RBSZ_SHIFT          1
#define DMA_DEFAULT_RBSZ        1536

/* Interrupt status/enable bits (channel 0) */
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

/* Normal (ring mode) descriptor, 16 bytes. */
#define DWMAC_DESC_SIZE         16

#define TDES2_BUF1_LEN_MASK     0x00003fffu

#define TDES3_OWN               BIT(31)
#define TDES3_CTXT              BIT(30)
#define TDES3_FD                BIT(29)
#define TDES3_LD                BIT(28)
#define TDES3_ES                BIT(15)

#define RDES3_OWN               BIT(31)
#define RDES3_CTXT              BIT(30)
#define RDES3_FD                BIT(29)
#define RDES3_LD                BIT(28)
#define RDES3_BUF1V             BIT(24)

/* Core ID reported in GMAC_VERSION: GMAC 5.20 */
#define DWMAC_CORE_5_20         0x00000052

/*
 * HW feature registers.  A single queue/channel GMAC 5.20 with 10/100/1000
 * support, MDIO master, RX checksum offload and 40-bit DMA addressing.
 */
#define DWMAC_HWF0              0x00010027
#define DWMAC_HWF1              0x00004104
#define DWMAC_HWF2              0x00000000
#define DWMAC_HWF3              0x00000000

#define DWMAC_DEFAULT_RING_LEN  256

static void dwmac_update_irq(LinkedSemiDWMACState *s)
{
    uint32_t status = s->regs[RIDX(R_DMA_CH0_STATUS)];
    uint32_t enable = s->regs[RIDX(R_DMA_CH0_INT_EN)];
    uint32_t mac_status = s->regs[RIDX(R_MAC_INT_STATUS)];
    uint32_t mac_enable = s->regs[RIDX(R_MAC_INT_EN)];
    uint32_t mtl_status = s->regs[RIDX(R_MTL_INT_STATUS)];
    uint32_t mtl_enable = s->regs[RIDX(R_MTL_INT_EN)];
    bool level;

    level = (status & enable) != 0 ||
            (mac_status & mac_enable) != 0 ||
            (mtl_status & mtl_enable) != 0;

    s->irq_level = level;
    /*
     * The line is level triggered: notify unconditionally so that a
     * still-pending source is re-latched by the interrupt controller even
     * when the level did not change (the controller drops pending bits
     * while the line stays asserted).
     */
    qemu_set_irq(s->irq, level);
}

static void dwmac_raise_irq(LinkedSemiDWMACState *s, uint32_t bits)
{
    s->regs[RIDX(R_DMA_CH0_STATUS)] |= bits;
    dwmac_update_irq(s);
}

static void dwmac_dma_fault(LinkedSemiDWMACState *s)
{
    s->dma_errors++;
    dwmac_raise_irq(s, DMA_STATUS_FBE | DMA_STATUS_AIS);
}

static bool dwmac_desc_read(dma_addr_t addr, uint32_t *d)
{
    return dma_memory_read(&address_space_memory, addr, d, DWMAC_DESC_SIZE,
                           MEMTXATTRS_UNSPECIFIED) == MEMTX_OK;
}

static bool dwmac_desc_write(dma_addr_t addr, const uint32_t *d)
{
    return dma_memory_write(&address_space_memory, addr, d, DWMAC_DESC_SIZE,
                            MEMTXATTRS_UNSPECIFIED) == MEMTX_OK;
}

static bool dwmac_dma_read(dma_addr_t addr, void *buf, uint32_t len)
{
    return dma_memory_read(&address_space_memory, addr, buf, len,
                           MEMTXATTRS_UNSPECIFIED) == MEMTX_OK;
}

static bool dwmac_dma_write(dma_addr_t addr, const void *buf, uint32_t len)
{
    return dma_memory_write(&address_space_memory, addr, buf, len,
                            MEMTXATTRS_UNSPECIFIED) == MEMTX_OK;
}

/* ------------------------------------------------------------------ */
/* PHY / MDIO                                                          */
/* ------------------------------------------------------------------ */

static void dwmac_phy_reset_defaults(LinkedSemiDWMACState *s)
{
    int i;

    memset(s->phy_regs, 0, sizeof(s->phy_regs));

    for (i = 0; i < LINKEDSEMI_DWMAC_PHY_MAX; i++) {
        uint16_t *r = &s->phy_regs[i * LINKEDSEMI_DWMAC_PHY_NR_REGS];

        r[MII_BMCR] = MII_BMCR_AUTOEN | MII_BMCR_FD | MII_BMCR_SPEED1000;
        r[MII_BMSR] = MII_BMSR_100TX_FD | MII_BMSR_100TX_HD |
                      MII_BMSR_10T_FD | MII_BMSR_10T_HD |
                      MII_BMSR_EXTSTAT | MII_BMSR_AN_COMP |
                      MII_BMSR_AUTONEG | MII_BMSR_LINK_ST;
        r[MII_PHYID1] = 0x0022;
        r[MII_PHYID2] = 0x1550;
        r[MII_ANAR] = MII_ANAR_TXFD | MII_ANAR_TX | MII_ANAR_10FD |
                      MII_ANAR_10 | MII_ANAR_CSMACD;
        r[MII_ANLPAR] = 0x41e1;
        r[MII_ANER] = 0x000f;
        r[MII_CTRL1000] = 0x0200;
        r[MII_STAT1000] = 0x0c00;
    }
}

/*
 * PHY registers 0 and 1 are emulated on read so that the link state
 * follows the QEMU backend.
 */
static uint16_t dwmac_phy_read(LinkedSemiDWMACState *s, uint32_t idx)
{
    uint16_t v = s->phy_regs[idx];
    uint32_t reg = idx % LINKEDSEMI_DWMAC_PHY_NR_REGS;

    switch (reg) {
    case MII_BMSR:
        if (s->link_up) {
            v |= MII_BMSR_LINK_ST | MII_BMSR_AN_COMP;
        } else {
            v &= ~(MII_BMSR_LINK_ST | MII_BMSR_AN_COMP);
        }
        break;
    case MII_STAT1000:
        if (s->link_up) {
            v |= 0x3000; /* link partner 1000BASE-T full/half duplex */
        } else {
            v &= ~0x3000;
        }
        break;
    default:
        break;
    }

    return v;
}

static void dwmac_mdio_access(LinkedSemiDWMACState *s, uint32_t v)
{
    uint32_t pa = (v & MII_ADDR_PA_MASK) >> MII_ADDR_PA_SHIFT;
    uint32_t gr = (v & MII_ADDR_GR_MASK) >> MII_ADDR_GR_SHIFT;
    uint32_t goc = (v & MII_ADDR_GOC_MASK) >> MII_ADDR_GOC_SHIFT;
    uint32_t idx = pa * LINKEDSEMI_DWMAC_PHY_NR_REGS + gr;

    if (!(v & MII_ADDR_GBUSY)) {
        s->regs[RIDX(R_MII_ADDR)] = v & ~MII_ADDR_GBUSY;
        return;
    }

    if (v & MII_ADDR_C45E) {
        /* Clause 45 is not implemented; complete the cycle with no data. */
        s->regs[RIDX(R_MII_DATA)] = 0;
    } else if (goc == MII_GOC_WRITE) {
        s->phy_regs[idx] = s->regs[RIDX(R_MII_DATA)] & 0xffff;
    } else if (goc == MII_GOC_READ) {
        s->regs[RIDX(R_MII_DATA)] = dwmac_phy_read(s, idx);
    }

    /* GBUSY self-clears as soon as the transaction has completed. */
    s->regs[RIDX(R_MII_ADDR)] = v & ~MII_ADDR_GBUSY;
}

/* ------------------------------------------------------------------ */
/* RX filtering                                                        */
/* ------------------------------------------------------------------ */

static bool dwmac_mac_address_match(LinkedSemiDWMACState *s,
                                    const uint8_t *buf)
{
    uint32_t hi = s->regs[RIDX(R_MAC_ADDR0_HIGH)];
    uint32_t lo = s->regs[RIDX(R_MAC_ADDR0_LOW)];

    /* No address programmed yet: let everything through. */
    if (!(hi & MAC_ADDR_HI_AE)) {
        return true;
    }

    return buf[0] == (lo & 0xff) &&
           buf[1] == ((lo >> 8) & 0xff) &&
           buf[2] == ((lo >> 16) & 0xff) &&
           buf[3] == ((lo >> 24) & 0xff) &&
           buf[4] == (hi & 0xff) &&
           buf[5] == ((hi >> 8) & 0xff);
}

static bool dwmac_accept_frame(LinkedSemiDWMACState *s, const uint8_t *buf,
                               size_t len)
{
    uint32_t filter = s->regs[RIDX(R_MAC_FRAME_FILTER)];

    if (filter & MAC_FILTER_PR) {
        return true;
    }
    if (len >= ETH_ALEN && (buf[0] & 0x01)) {
        /* Broadcast or multicast: accepted unconditionally. */
        return true;
    }
    if (len < ETH_ALEN) {
        return false;
    }

    return dwmac_mac_address_match(s, buf);
}

/* ------------------------------------------------------------------ */
/* Data path                                                           */
/* ------------------------------------------------------------------ */

static void dwmac_send_frame(LinkedSemiDWMACState *s)
{
    uint32_t len = s->tx_frame_len;

    if (len < LINKEDSEMI_DWMAC_MIN_FRAME) {
        memset(s->tx_frame + len, 0, LINKEDSEMI_DWMAC_MIN_FRAME - len);
        len = LINKEDSEMI_DWMAC_MIN_FRAME;
    }

    qemu_send_packet(qemu_get_queue(s->nic), s->tx_frame, len);
    s->tx_packets++;
    s->tx_bytes += len;
}

static void dwmac_tx_bh(void *opaque)
{
    LinkedSemiDWMACState *s = opaque;
    uint32_t ring_len = s->tx_ring_len ? s->tx_ring_len :
                        DWMAC_DEFAULT_RING_LEN;
    bool completed = false;
    bool drop = false;
    uint32_t i;

    if (!s->tx_enabled) {
        return;
    }

    for (i = 0; i < ring_len; i++) {
        dma_addr_t daddr = s->tx_base +
                           (dma_addr_t)s->tx_cur * DWMAC_DESC_SIZE;
        uint32_t d[4];
        uint32_t des3, status, len;

        if (!dwmac_desc_read(daddr, d)) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: failed to read TX descriptor @0x%" PRIx64 "\n",
                          TYPE_LINKEDSEMI_DWMAC, (uint64_t)daddr);
            dwmac_dma_fault(s);
            return;
        }

        des3 = le32_to_cpu(d[3]);
        if (!(des3 & TDES3_OWN)) {
            break;
        }

        if (des3 & TDES3_CTXT) {
            /* Timestamp/context descriptor: consume it. */
            memset(d, 0, sizeof(d));
            if (!dwmac_desc_write(daddr, d)) {
                dwmac_dma_fault(s);
                return;
            }
            s->tx_cur = (s->tx_cur + 1) % ring_len;
            continue;
        }

        if (des3 & TDES3_FD) {
            s->tx_frame_len = 0;
            drop = false;
        }

        len = le32_to_cpu(d[2]) & TDES2_BUF1_LEN_MASK;
        if (drop || len > LINKEDSEMI_DWMAC_MAX_FRAME - s->tx_frame_len) {
            drop = true;
        } else if (len) {
            dma_addr_t baddr = (dma_addr_t)le32_to_cpu(d[0]) |
                               ((dma_addr_t)le32_to_cpu(d[1]) << 32);

            if (!dwmac_dma_read(baddr, s->tx_frame + s->tx_frame_len, len)) {
                qemu_log_mask(LOG_GUEST_ERROR,
                              "%s: failed to read TX buffer @0x%" PRIx64 "\n",
                              TYPE_LINKEDSEMI_DWMAC, (uint64_t)baddr);
                dwmac_dma_fault(s);
                return;
            }
            s->tx_frame_len += len;
        }

        /*
         * Writeback: OWN cleared and first/last flags preserved.  A frame
         * rejected for exceeding the maximum frame size sets the error
         * summary on its last segment, as the hardware does, so that the
         * driver accounts it as a TX error instead of assuming success.
         */
        status = des3 & (TDES3_FD | TDES3_LD);
        if (drop && (des3 & TDES3_LD)) {
            status |= TDES3_ES;
            s->tx_errors++;
        }
        d[3] = cpu_to_le32(status);
        if (!dwmac_desc_write(daddr, d)) {
            dwmac_dma_fault(s);
            return;
        }
        s->tx_cur = (s->tx_cur + 1) % ring_len;

        if (des3 & TDES3_LD) {
            if (!drop) {
                dwmac_send_frame(s);
            }
            drop = false;
            s->tx_frame_len = 0;
            completed = true;
        }
    }

    if (completed) {
        dwmac_raise_irq(s, DMA_STATUS_TI | DMA_STATUS_NIS);
    }
}

static void dwmac_rx_bh(void *opaque)
{
    LinkedSemiDWMACState *s = opaque;
    uint32_t ring_len = s->rx_ring_len ? s->rx_ring_len :
                        DWMAC_DEFAULT_RING_LEN;
    uint32_t rbsz, i;
    bool completed = false;

    if (!s->rx_enabled) {
        return;
    }

    rbsz = (s->regs[RIDX(R_DMA_CH0_RX_CONTROL)] & DMA_RBSZ_MASK) >>
           DMA_RBSZ_SHIFT;
    if (rbsz == 0) {
        /* Not programmed yet: use the usual stmmac buffer size. */
        rbsz = DMA_DEFAULT_RBSZ;
    }

    for (i = 0; i < ring_len && s->rxq_count > 0; i++) {
        dma_addr_t daddr = s->rx_base +
                           (dma_addr_t)s->rx_cur * DWMAC_DESC_SIZE;
        LinkedSemiDWMACRxPacket *pkt;
        dma_addr_t baddr;
        uint32_t d[4], des3, len, crc;
        uint8_t fcs[4];

        if (!dwmac_desc_read(daddr, d)) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: failed to read RX descriptor @0x%" PRIx64 "\n",
                          TYPE_LINKEDSEMI_DWMAC, (uint64_t)daddr);
            dwmac_dma_fault(s);
            break;
        }

        des3 = le32_to_cpu(d[3]);
        if (!(des3 & RDES3_OWN) || !(des3 & RDES3_BUF1V)) {
            break;
        }

        if (des3 & RDES3_CTXT) {
            memset(d, 0, sizeof(d));
            if (!dwmac_desc_write(daddr, d)) {
                dwmac_dma_fault(s);
                break;
            }
            s->rx_cur = (s->rx_cur + 1) % ring_len;
            continue;
        }

        pkt = &s->rxq[s->rxq_tail];
        len = pkt->len;
        baddr = (dma_addr_t)le32_to_cpu(d[0]) |
                ((dma_addr_t)le32_to_cpu(d[1]) << 32);

        if (len + 4 > rbsz) {
            /* Buffer too small: drop this frame, keep the descriptor. */
            s->rx_dropped++;
            s->rxq_tail = (s->rxq_tail + 1) % LINKEDSEMI_DWMAC_RXQ_DEPTH;
            s->rxq_count--;
            continue;
        }

        if (len < LINKEDSEMI_DWMAC_MIN_FRAME) {
            memset(pkt->data + len, 0, LINKEDSEMI_DWMAC_MIN_FRAME - len);
            len = LINKEDSEMI_DWMAC_MIN_FRAME;
        }

        if (!dwmac_dma_write(baddr, pkt->data, len)) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: failed to write RX buffer @0x%" PRIx64 "\n",
                          TYPE_LINKEDSEMI_DWMAC, (uint64_t)baddr);
            dwmac_dma_fault(s);
            break;
        }

        /*
         * The MAC writes the 4-byte FCS into the buffer and reports a
         * frame length that includes it; the driver always strips
         * ETH_FCS_LEN from the last descriptor of a frame.
         */
        crc = ~net_crc32_le(pkt->data, len);
        stl_le_p(fcs, crc);
        if (!dwmac_dma_write(baddr + len, fcs, sizeof(fcs))) {
            dwmac_dma_fault(s);
            break;
        }

        /*
         * Writeback format: buffer addresses and checksum status are
         * cleared, frame length (including FCS) plus FD/LD, OWN = 0.
         */
        d[0] = 0;
        d[1] = 0;
        d[2] = 0;
        d[3] = cpu_to_le32((uint32_t)(len + sizeof(fcs)) |
                           RDES3_FD | RDES3_LD);
        if (!dwmac_desc_write(daddr, d)) {
            dwmac_dma_fault(s);
            break;
        }

        s->rx_cur = (s->rx_cur + 1) % ring_len;
        s->rxq_tail = (s->rxq_tail + 1) % LINKEDSEMI_DWMAC_RXQ_DEPTH;
        s->rxq_count--;
        s->rx_packets++;
        s->rx_bytes += len;
        completed = true;
    }

    if (completed) {
        dwmac_raise_irq(s, DMA_STATUS_RI | DMA_STATUS_NIS);
    }

    if (s->rxq_count < LINKEDSEMI_DWMAC_RXQ_DEPTH) {
        qemu_flush_queued_packets(qemu_get_queue(s->nic));
    }
}

/* ------------------------------------------------------------------ */
/* Net backend callbacks                                               */
/* ------------------------------------------------------------------ */

static bool dwmac_can_receive(NetClientState *nc)
{
    LinkedSemiDWMACState *s = qemu_get_nic_opaque(nc);

    return s->rx_enabled && s->link_up &&
           s->rxq_count < LINKEDSEMI_DWMAC_RXQ_DEPTH;
}

static ssize_t dwmac_receive(NetClientState *nc, const uint8_t *buf,
                             size_t size)
{
    LinkedSemiDWMACState *s = qemu_get_nic_opaque(nc);
    LinkedSemiDWMACRxPacket *pkt;

    if (!dwmac_can_receive(nc)) {
        return 0;
    }

    if (size < ETH_HLEN || size > LINKEDSEMI_DWMAC_MAX_RX_FRAME) {
        s->rx_dropped++;
        return size;
    }

    if (!dwmac_accept_frame(s, buf, size)) {
        s->rx_dropped++;
        return size;
    }

    pkt = &s->rxq[s->rxq_head];
    memcpy(pkt->data, buf, size);
    pkt->len = size;
    s->rxq_head = (s->rxq_head + 1) % LINKEDSEMI_DWMAC_RXQ_DEPTH;
    s->rxq_count++;

    qemu_bh_schedule(s->rx_bh);

    return size;
}

static void dwmac_cleanup(NetClientState *nc)
{
    /* Nothing to do: the device owns the NIC state. */
}

static void dwmac_set_link(NetClientState *nc)
{
    LinkedSemiDWMACState *s = qemu_get_nic_opaque(nc);

    s->link_up = !nc->link_down;

    if (s->link_up) {
        qemu_bh_schedule(s->rx_bh);
    }
}

static NetClientInfo net_linkedsemi_dwmac_info = {
    .type = NET_CLIENT_DRIVER_NIC,
    .size = sizeof(NICState),
    .can_receive = dwmac_can_receive,
    .receive = dwmac_receive,
    .cleanup = dwmac_cleanup,
    .link_status_changed = dwmac_set_link,
};

/* ------------------------------------------------------------------ */
/* MMIO                                                                */
/* ------------------------------------------------------------------ */

static uint64_t linkedsemi_dwmac_read(void *opaque, hwaddr addr,
                                      unsigned int size)
{
    LinkedSemiDWMACState *s = opaque;

    switch (addr) {
    case R_GMAC_VERSION:
        return s->version_id;
    case R_GMAC_HW_FEATURE0:
        return DWMAC_HWF0;
    case R_GMAC_HW_FEATURE1:
        return DWMAC_HWF1;
    case R_GMAC_HW_FEATURE2:
        return DWMAC_HWF2;
    case R_GMAC_HW_FEATURE3:
        return DWMAC_HWF3;
    case R_MAC_INT_STATUS:
    case R_MTL_INT_STATUS:
        /* No MAC/MTL event is ever reported through these registers. */
        return 0;
    case R_MII_ADDR:
        return s->regs[RIDX(R_MII_ADDR)] & ~MII_ADDR_GBUSY;
    case R_DMA_MODE:
        return s->regs[RIDX(R_DMA_MODE)] & ~DMA_MODE_SWR;
    case R_DMA_CH0_CUR_TX_DESC:
        return (uint32_t)(s->tx_cur * DWMAC_DESC_SIZE);
    case R_DMA_CH0_CUR_RX_DESC:
        return (uint32_t)(s->rx_cur * DWMAC_DESC_SIZE);
    default:
        if (addr >= LINKEDSEMI_DWMAC_REG_SIZE) {
            return 0;
        }
        return s->regs[RIDX(addr)];
    }
}

static void dwmac_dma_soft_reset(LinkedSemiDWMACState *s)
{
    uint32_t off;

    for (off = R_DMA_MODE; off < R_DMA_BLOCK_END; off += 4) {
        s->regs[RIDX(off)] = 0;
    }

    s->tx_base = 0;
    s->rx_base = 0;
    s->tx_cur = 0;
    s->rx_cur = 0;
    s->tx_tail = 0;
    s->rx_tail = 0;
    s->tx_ring_len = DWMAC_DEFAULT_RING_LEN;
    s->rx_ring_len = DWMAC_DEFAULT_RING_LEN;
    s->tx_frame_len = 0;

    dwmac_update_irq(s);
}

/*
 * TX/RX base addresses are split across a high/low register pair.  Store the
 * half that was written and recompute the cached 64-bit address from both
 * registers, so the data plane never has to recombine them itself.
 */
static void dwmac_set_tx_base(LinkedSemiDWMACState *s, uint32_t addr,
                              uint32_t v)
{
    s->regs[RIDX(addr)] = v;
    s->tx_base = ((uint64_t)s->regs[RIDX(R_DMA_CH0_TX_BASE_HI)] << 32) |
                 s->regs[RIDX(R_DMA_CH0_TX_BASE)];
}

static void dwmac_set_rx_base(LinkedSemiDWMACState *s, uint32_t addr,
                              uint32_t v)
{
    s->regs[RIDX(addr)] = v;
    s->rx_base = ((uint64_t)s->regs[RIDX(R_DMA_CH0_RX_BASE_HI)] << 32) |
                 s->regs[RIDX(R_DMA_CH0_RX_BASE)];
}

static void linkedsemi_dwmac_write(void *opaque, hwaddr addr,
                                   uint64_t value, unsigned int size)
{
    LinkedSemiDWMACState *s = opaque;
    uint32_t v = value;

    if (addr >= LINKEDSEMI_DWMAC_REG_SIZE) {
        return;
    }

    switch (addr) {
    case R_MAC_CONFIG:
        s->regs[RIDX(addr)] = v;
        s->tx_enabled = !!(v & MAC_CONFIG_TE);
        s->rx_enabled = !!(v & MAC_CONFIG_RE);
        if (s->rx_enabled) {
            qemu_bh_schedule(s->rx_bh);
        }
        break;
    case R_MII_ADDR:
        dwmac_mdio_access(s, v);
        break;
    case R_DMA_MODE:
        s->regs[RIDX(addr)] = v & ~DMA_MODE_SWR;
        if (v & DMA_MODE_SWR) {
            dwmac_dma_soft_reset(s);
        }
        break;
    case R_DMA_CH0_CONTROL:
        /* Channel control: DSL/PBLX8 only, no start bit. */
        s->regs[RIDX(addr)] = v;
        break;
    case R_DMA_CH0_TX_CONTROL:
        s->regs[RIDX(addr)] = v;
        if (v & DMA_CONTROL_ST) {
            qemu_bh_schedule(s->tx_bh);
        }
        break;
    case R_DMA_CH0_RX_CONTROL:
        s->regs[RIDX(addr)] = v;
        if (v & DMA_CONTROL_SR) {
            qemu_bh_schedule(s->rx_bh);
        }
        break;
    case R_DMA_CH0_TX_BASE_HI:
    case R_DMA_CH0_TX_BASE:
        dwmac_set_tx_base(s, addr, v);
        break;
    case R_DMA_CH0_RX_BASE_HI:
    case R_DMA_CH0_RX_BASE:
        dwmac_set_rx_base(s, addr, v);
        break;
    case R_DMA_CH0_TX_TAIL:
        s->regs[RIDX(addr)] = v;
        s->tx_tail = v;
        qemu_bh_schedule(s->tx_bh);
        break;
    case R_DMA_CH0_RX_TAIL:
        s->regs[RIDX(addr)] = v;
        s->rx_tail = v;
        qemu_bh_schedule(s->rx_bh);
        break;
    case R_DMA_CH0_TX_RING_LEN:
        s->regs[RIDX(addr)] = v;
        s->tx_ring_len = (v & 0x3ff) + 1;
        break;
    case R_DMA_CH0_RX_RING_LEN:
        s->regs[RIDX(addr)] = v;
        s->rx_ring_len = (v & 0x3ff) + 1;
        break;
    case R_DMA_CH0_INT_EN:
        s->regs[RIDX(addr)] = v;
        break;
    case R_DMA_CH0_STATUS:
    case R_MAC_INT_STATUS:
    case R_MTL_INT_STATUS:
        /* RW1C status registers. */
        s->regs[RIDX(addr)] &= ~v;
        break;
    default:
        s->regs[RIDX(addr)] = v;
        break;
    }

    dwmac_update_irq(s);
}

static const MemoryRegionOps linkedsemi_dwmac_ops = {
    .read = linkedsemi_dwmac_read,
    .write = linkedsemi_dwmac_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/* ------------------------------------------------------------------ */
/* Device lifecycle                                                    */
/* ------------------------------------------------------------------ */

static void dwmac_reset_regs(LinkedSemiDWMACState *s)
{
    memset(s->regs, 0, sizeof(s->regs));

    s->version_id = DWMAC_CORE_5_20;
    s->tx_enabled = false;
    s->rx_enabled = false;
    s->irq_level = false;

    s->tx_base = 0;
    s->rx_base = 0;
    s->tx_cur = 0;
    s->rx_cur = 0;
    s->tx_tail = 0;
    s->rx_tail = 0;
    s->tx_ring_len = DWMAC_DEFAULT_RING_LEN;
    s->rx_ring_len = DWMAC_DEFAULT_RING_LEN;

    s->tx_frame_len = 0;

    s->rxq_head = 0;
    s->rxq_tail = 0;
    s->rxq_count = 0;

    s->tx_packets = 0;
    s->tx_bytes = 0;
    s->tx_dropped = 0;
    s->tx_errors = 0;
    s->rx_packets = 0;
    s->rx_bytes = 0;
    s->rx_dropped = 0;
    s->rx_errors = 0;
    s->dma_errors = 0;
}

static void linkedsemi_dwmac_reset(DeviceState *dev)
{
    LinkedSemiDWMACState *s = LINKEDSEMI_DWMAC(dev);

    if (s->tx_bh) {
        qemu_bh_cancel(s->tx_bh);
    }
    if (s->rx_bh) {
        qemu_bh_cancel(s->rx_bh);
    }

    dwmac_reset_regs(s);
    dwmac_phy_reset_defaults(s);
    dwmac_update_irq(s);
}

static void linkedsemi_dwmac_realize(DeviceState *dev, Error **errp)
{
    LinkedSemiDWMACState *s = LINKEDSEMI_DWMAC(dev);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_dwmac_ops, s,
                          TYPE_LINKEDSEMI_DWMAC, LINKEDSEMI_DWMAC_REG_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    qemu_macaddr_default_if_unset(&s->conf.macaddr);

    s->nic = qemu_new_nic(&net_linkedsemi_dwmac_info, &s->conf,
                          TYPE_LINKEDSEMI_DWMAC, dev->id,
                          &dev->mem_reentrancy_guard, s);
    qemu_format_nic_info_str(qemu_get_queue(s->nic), s->conf.macaddr.a);

    s->tx_bh = qemu_bh_new(dwmac_tx_bh, s);
    s->rx_bh = qemu_bh_new(dwmac_rx_bh, s);

    dwmac_reset_regs(s);
    dwmac_phy_reset_defaults(s);

    /* Present the net backend address as MAC address 0. */
    s->regs[RIDX(R_MAC_ADDR0_HIGH)] = MAC_ADDR_HI_AE |
        (s->conf.macaddr.a[5] << 8) | s->conf.macaddr.a[4];
    s->regs[RIDX(R_MAC_ADDR0_LOW)] = (s->conf.macaddr.a[3] << 24) |
        (s->conf.macaddr.a[2] << 16) |
        (s->conf.macaddr.a[1] << 8) | s->conf.macaddr.a[0];

    s->link_up = true;
}

static void linkedsemi_dwmac_unrealize(DeviceState *dev)
{
    LinkedSemiDWMACState *s = LINKEDSEMI_DWMAC(dev);

    qemu_bh_delete(s->tx_bh);
    qemu_bh_delete(s->rx_bh);
    s->tx_bh = NULL;
    s->rx_bh = NULL;

    qemu_del_nic(s->nic);
}

static int linkedsemi_dwmac_post_load(void *opaque, int version_id)
{
    LinkedSemiDWMACState *s = opaque;

    s->tx_frame_len = 0;
    s->rxq_head = 0;
    s->rxq_tail = 0;
    s->rxq_count = 0;

    dwmac_update_irq(s);
    qemu_bh_schedule(s->tx_bh);
    qemu_bh_schedule(s->rx_bh);

    return 0;
}

static const VMStateDescription vmstate_linkedsemi_dwmac = {
    .name = TYPE_LINKEDSEMI_DWMAC,
    .version_id = 1,
    .minimum_version_id = 1,
    .post_load = linkedsemi_dwmac_post_load,
    .fields = (VMStateField[]) {
        VMSTATE_UINT32_ARRAY(regs, LinkedSemiDWMACState,
                             LINKEDSEMI_DWMAC_NR_REGS),
        VMSTATE_UINT16_ARRAY(phy_regs, LinkedSemiDWMACState,
                             LINKEDSEMI_DWMAC_PHY_REGS),
        VMSTATE_BOOL(tx_enabled, LinkedSemiDWMACState),
        VMSTATE_BOOL(rx_enabled, LinkedSemiDWMACState),
        VMSTATE_BOOL(link_up, LinkedSemiDWMACState),
        VMSTATE_UINT64(tx_base, LinkedSemiDWMACState),
        VMSTATE_UINT64(rx_base, LinkedSemiDWMACState),
        VMSTATE_UINT32(tx_ring_len, LinkedSemiDWMACState),
        VMSTATE_UINT32(rx_ring_len, LinkedSemiDWMACState),
        VMSTATE_UINT32(tx_cur, LinkedSemiDWMACState),
        VMSTATE_UINT32(rx_cur, LinkedSemiDWMACState),
        VMSTATE_UINT32(tx_tail, LinkedSemiDWMACState),
        VMSTATE_UINT32(rx_tail, LinkedSemiDWMACState),
        VMSTATE_UINT64(tx_packets, LinkedSemiDWMACState),
        VMSTATE_UINT64(tx_bytes, LinkedSemiDWMACState),
        VMSTATE_UINT64(tx_dropped, LinkedSemiDWMACState),
        VMSTATE_UINT64(tx_errors, LinkedSemiDWMACState),
        VMSTATE_UINT64(rx_packets, LinkedSemiDWMACState),
        VMSTATE_UINT64(rx_bytes, LinkedSemiDWMACState),
        VMSTATE_UINT64(rx_dropped, LinkedSemiDWMACState),
        VMSTATE_UINT64(rx_errors, LinkedSemiDWMACState),
        VMSTATE_UINT64(dma_errors, LinkedSemiDWMACState),
        VMSTATE_END_OF_LIST()
    },
};

static Property linkedsemi_dwmac_properties[] = {
    DEFINE_NIC_PROPERTIES(LinkedSemiDWMACState, conf),
    DEFINE_PROP_END_OF_LIST(),
};

static void linkedsemi_dwmac_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    set_bit(DEVICE_CATEGORY_NETWORK, dc->categories);
    dc->desc = "Linkedsemi Synopsys DWMAC 5.20";
    dc->realize = linkedsemi_dwmac_realize;
    dc->unrealize = linkedsemi_dwmac_unrealize;
    dc->reset = linkedsemi_dwmac_reset;
    dc->vmsd = &vmstate_linkedsemi_dwmac;
    device_class_set_props(dc, linkedsemi_dwmac_properties);
}

static const TypeInfo linkedsemi_dwmac_types[] = {
    {
        .name = TYPE_LINKEDSEMI_DWMAC,
        .parent = TYPE_SYS_BUS_DEVICE,
        .instance_size = sizeof(LinkedSemiDWMACState),
        .class_init = linkedsemi_dwmac_class_init,
    },
};
DEFINE_TYPES(linkedsemi_dwmac_types)

/*
 * Create, realize and map a Linkedsemi DWMAC controller.
 *
 * @addr: MMIO base address
 * @irq:  controller interrupt line; may be NULL when the line is unused
 *
 * Returns: pointer to the created DeviceState
 */
DeviceState *linkedsemi_dwmac_create(hwaddr addr, qemu_irq irq,
                                     const char *alias)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_DWMAC);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    qemu_configure_nic_device(dev, true, alias);
    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

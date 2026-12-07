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
 */

#ifndef HW_NET_LINKEDSEMI_DWMAC_H
#define HW_NET_LINKEDSEMI_DWMAC_H

#include "hw/irq.h"
#include "hw/sysbus.h"
#include "net/net.h"

#define LINKEDSEMI_DWMAC_REG_SIZE      0x4000
#define LINKEDSEMI_DWMAC_NR_REGS       (LINKEDSEMI_DWMAC_REG_SIZE / 4)

#define LINKEDSEMI_DWMAC_PHY_MAX       32
#define LINKEDSEMI_DWMAC_PHY_NR_REGS   32
#define LINKEDSEMI_DWMAC_PHY_REGS      \
    (LINKEDSEMI_DWMAC_PHY_MAX * LINKEDSEMI_DWMAC_PHY_NR_REGS)

#define LINKEDSEMI_DWMAC_MAX_FRAME     16384
#define LINKEDSEMI_DWMAC_MAX_RX_FRAME  1522
#define LINKEDSEMI_DWMAC_MIN_FRAME     60
#define LINKEDSEMI_DWMAC_RXQ_DEPTH     64
#define LINKEDSEMI_DWMAC_RXQ_PKT_SIZE  2048

#define TYPE_LINKEDSEMI_DWMAC "linkedsemi-dwmac"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiDWMACState, LINKEDSEMI_DWMAC)

typedef struct LinkedSemiDWMACRxPacket {
    uint8_t data[LINKEDSEMI_DWMAC_RXQ_PKT_SIZE];
    uint16_t len;
} LinkedSemiDWMACRxPacket;

struct LinkedSemiDWMACState {
    /*< private >*/
    SysBusDevice parent_obj;

    /*< public >*/
    MemoryRegion iomem;
    qemu_irq irq;

    NICState *nic;
    NICConf conf;

    QEMUBH *tx_bh;
    QEMUBH *rx_bh;

    uint32_t regs[LINKEDSEMI_DWMAC_NR_REGS];
    uint16_t phy_regs[LINKEDSEMI_DWMAC_PHY_REGS];

    bool tx_enabled;
    bool rx_enabled;
    bool link_up;
    bool irq_level;

    uint64_t tx_base;
    uint64_t rx_base;
    uint32_t tx_ring_len;
    uint32_t rx_ring_len;
    uint32_t tx_cur;
    uint32_t rx_cur;
    uint32_t tx_tail;
    uint32_t rx_tail;

    uint8_t tx_frame[LINKEDSEMI_DWMAC_MAX_FRAME];
    uint32_t tx_frame_len;

    LinkedSemiDWMACRxPacket rxq[LINKEDSEMI_DWMAC_RXQ_DEPTH];
    uint32_t rxq_head;
    uint32_t rxq_tail;
    uint32_t rxq_count;

    uint64_t tx_packets;
    uint64_t tx_bytes;
    uint64_t tx_dropped;
    uint64_t tx_errors;
    uint64_t rx_packets;
    uint64_t rx_bytes;
    uint64_t rx_dropped;
    uint64_t rx_errors;
    uint64_t dma_errors;

    uint32_t version_id;
};

/*
 * Create, realize and map a Linkedsemi DWMAC controller.
 *
 * @addr: MMIO base address
 * @irq:  controller interrupt line; may be NULL when the line is unused
 * @alias: optional -nic model alias used to match a network backend
 *
 * Returns: pointer to the created DeviceState
 */
DeviceState *linkedsemi_dwmac_create(hwaddr addr, qemu_irq irq,
                                     const char *alias);

#endif /* HW_NET_LINKEDSEMI_DWMAC_H */

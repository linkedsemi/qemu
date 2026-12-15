/*
 * Linkedsemi CMU910PIX SGPIO monitor emulation (Slave Serial GPIO).
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_GPIO_LINKEDSEMI_SGPIO_MONITOR_H
#define HW_GPIO_LINKEDSEMI_SGPIO_MONITOR_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"

#define TYPE_LINKEDSEMI_SGPIO_MONITOR "linkedsemi-sgpio-monitor"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedsemiSGPIOMonitorState, LINKEDSEMI_SGPIO_MONITOR)

/*
 * The monitor is a passive SFF-8485/8489 bus snooper: one frame carries three
 * bits per drive for up to 32 drives, i.e. 96 bits per direction, which the
 * manual splits into three 32-bit words (UM V0.6 §3.43).
 * It watches the on-chip SGPIO master, so a frame word is one master group
 * (32 lanes): INITIATORn mirrors master group n (SDataOut) and TARGETn
 * mirrors the master input frame of group n (SDataIn).
 */
#define LINKEDSEMI_SGPIO_MON_WORDS       3
#define LINKEDSEMI_SGPIO_MON_DRIVES      32
#define LINKEDSEMI_SGPIO_MON_MMIO_SIZE   0x1000
#define LINKEDSEMI_SGPIO_MON_REG_END     0x020

/* UM V0.6 §3.43.2.1-§3.43.2.8 */
#define LINKEDSEMI_R_SGPIO_MON_INITIATOR(n)  (0x000 + 0x004 * (n))
#define LINKEDSEMI_R_SGPIO_MON_TARGET(n)     (0x00c + 0x004 * (n))
#define LINKEDSEMI_R_SGPIO_MON_SLAVE_STATUS  0x018
#define LINKEDSEMI_R_SGPIO_MON_SLAVE_INTR    0x01c

/* 0x018: slave_status */
REG32(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, LINKEDSEMI_R_SGPIO_MON_SLAVE_STATUS)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, SLOAD_PATTERN, 16, 4)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, DATA_UPD,       7, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, ORDER,          6, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, CAP_DLY,        5, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, EN,             4, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, CPOL,           3, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, CPHA0,          2, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, CPHA1,          1, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, VALID_FRAME,    0, 1)

#define LINKEDSEMI_SGPIO_MON_STATUS_WMASK                       \
    (R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_SLOAD_PATTERN_MASK |   \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_DATA_UPD_MASK |        \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_ORDER_MASK |           \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_CAP_DLY_MASK |         \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_EN_MASK |              \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_CPOL_MASK |            \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_CPHA0_MASK |           \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_CPHA1_MASK)

/* cap_dly, cpha0 and cpha1 reset to one */
#define LINKEDSEMI_SGPIO_MON_STATUS_RESET                       \
    (R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_CAP_DLY_MASK |         \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_CPHA0_MASK |           \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_CPHA1_MASK)

/* 0x01c: slave_intr */
REG32(LINKEDSEMI_SGPIO_MON_SLAVE_INTR, LINKEDSEMI_R_SGPIO_MON_SLAVE_INTR)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_INTR, INTR_EN,   16, 1)
    FIELD(LINKEDSEMI_SGPIO_MON_SLAVE_INTR, NEW_FRAME,  0, 1)

#define LINKEDSEMI_SGPIO_MON_INTR_WMASK                         \
    (R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_INTR_EN_MASK |           \
     R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_NEW_FRAME_MASK)

struct LinkedsemiSGPIOMonitorState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;

    /* latched frames, guest visible */
    uint32_t     initiator[LINKEDSEMI_SGPIO_MON_WORDS];
    uint32_t     target[LINKEDSEMI_SGPIO_MON_WORDS];
    /* words of the frame being received */
    uint32_t     shadow_initiator[LINKEDSEMI_SGPIO_MON_WORDS];
    uint32_t     shadow_target[LINKEDSEMI_SGPIO_MON_WORDS];

    uint32_t     slave_status;   /* bits 19:16 and 7:1 */
    uint32_t     slave_intr;     /* intr_en | new_frame */

    uint8_t      painted;        /* groups 0..2 seen since the last frame */
    bool         frame_seen;
    bool         valid_frame;

    /* SoC instance number: 0 = SGPIO_monitor, 1 = SGPIO_monitor1 */
    uint8_t      device_id;
};

/*
 * Called by hw/gpio/linkedsemi_sgpio.c when the observed master writes an
 * output frame word (SDataOut) or receives an input frame word (SDataIn).
 */
void linkedsemi_sgpio_monitor_observe_data(LinkedsemiSGPIOMonitorState *s,
                                           unsigned group, uint32_t value);
void linkedsemi_sgpio_monitor_observe_input(LinkedsemiSGPIOMonitorState *s,
                                            unsigned group, uint32_t value);

DeviceState *linkedsemi_sgpio_monitor_create(hwaddr addr, qemu_irq irq,
                                             unsigned device_id);

#endif /* HW_GPIO_LINKEDSEMI_SGPIO_MONITOR_H */

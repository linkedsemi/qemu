/*
 * Linkedsemi CMU910PIX JTAG Master emulation.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_LINKEDSEMI_JTAGM_H
#define HW_MISC_LINKEDSEMI_JTAGM_H

#include "qom/object.h"
#include "hw/sysbus.h"

#define TYPE_LINKEDSEMI_JTAGM "linkedsemi-jtagm"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiJtagmState, LINKEDSEMI_JTAGM)

/*
 * Register offsets, UM V0.6 section 3.23.2 (SYSCTRL1..13).
 * The block decodes a 4 KiB window; only 0x00-0x30 are registers.
 */
#define LINKEDSEMI_R_JTAGM_INTR_MSK    0x00    /* SYSCTRL1 */
#define LINKEDSEMI_R_JTAGM_INTR_CLR    0x04    /* SYSCTRL2 */
#define LINKEDSEMI_R_JTAGM_INTR_STT    0x08    /* SYSCTRL3 */
#define LINKEDSEMI_R_JTAGM_INTR_RAW    0x0c    /* SYSCTRL4 */
#define LINKEDSEMI_R_JTAGM_TMS         0x10    /* SYSCTRL5 */
#define LINKEDSEMI_R_JTAGM_TDI         0x14    /* SYSCTRL6 */
#define LINKEDSEMI_R_JTAGM_DW          0x18    /* SYSCTRL7 */
#define LINKEDSEMI_R_JTAGM_TDO         0x1c    /* SYSCTRL8 */
#define LINKEDSEMI_R_JTAGM_FIFO_PUSH   0x20    /* SYSCTRL9 */
#define LINKEDSEMI_R_JTAGM_CTRL        0x24    /* SYSCTRL10 */
#define LINKEDSEMI_R_JTAGM_TRST        0x28    /* SYSCTRL11 */
#define LINKEDSEMI_R_JTAGM_FIFO_WREN   0x2c    /* SYSCTRL12 */
#define LINKEDSEMI_R_JTAGM_TDO_FT      0x30    /* SYSCTRL13 */

#define LINKEDSEMI_JTAGM_MMIO_SIZE     0x1000
#define LINKEDSEMI_JTAGM_FIFO_DEPTH    16

/* Interrupt bits (SYSCTRL1/2/3/4), named as in the manual. */
#define LINKEDSEMI_JTAGM_INTR_TX_FIFO_FULL          (1u << 0)
#define LINKEDSEMI_JTAGM_INTR_TX_FIFO_EMPTY         (1u << 1)
#define LINKEDSEMI_JTAGM_INTR_RX_FIFO_FULL          (1u << 2)
#define LINKEDSEMI_JTAGM_INTR_RX_FIFO_EMPTY         (1u << 3)
#define LINKEDSEMI_JTAGM_INTR_RX_FIFO_ALMOST_FULL   (1u << 4)
#define LINKEDSEMI_JTAGM_INTR_BITS                  0x1f

/* SYSCTRL9: FIFO push strobes, valid while SYSCTRL12 bit 0 is set. */
#define LINKEDSEMI_JTAGM_FIFO_PUSH_TMS  (1u << 0)
#define LINKEDSEMI_JTAGM_FIFO_PUSH_TDI  (1u << 1)
#define LINKEDSEMI_JTAGM_FIFO_PUSH_DW   (1u << 2)
#define LINKEDSEMI_JTAGM_FIFO_PUSH_ALL  0x7

/* SYSCTRL10: TCK divider and capture delays. */
#define LINKEDSEMI_JTAGM_CTRL_TCK_DIV_MASK      0x00000fff
#define LINKEDSEMI_JTAGM_CTRL_TXD_CAP_DLY_MASK  (0x1fu << 16)
#define LINKEDSEMI_JTAGM_CTRL_RXD_CAP_DLY_MASK  (0x1fu << 24)
#define LINKEDSEMI_JTAGM_CTRL_WMASK             0x1f1f0fff

#define LINKEDSEMI_JTAGM_CTRL_RESET             0x01010008
#define LINKEDSEMI_JTAGM_DW_MASK                0x3f
#define LINKEDSEMI_JTAGM_TDO_FT_MASK            0xf
#define LINKEDSEMI_JTAGM_TDO_FT_RESET           8

typedef struct JtagmFifo {
    uint32_t data[LINKEDSEMI_JTAGM_FIFO_DEPTH];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
} JtagmFifo;

struct LinkedSemiJtagmState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq irq;

    /* Peer TAP implementing TYPE_JTAG_TARGET, set by the machine. */
    Object *target;

    JtagmFifo tms_fifo;
    JtagmFifo tdi_fifo;
    JtagmFifo dw_fifo;
    JtagmFifo tdo_fifo;

    uint32_t tms_wdata;
    uint32_t tdi_wdata;
    uint32_t dw_wdata;
    uint32_t intr_msk;
    uint32_t ctrl;
    uint32_t trst_ctl;
    uint32_t fifo_wren;
    uint32_t tdo_ft;
};

DeviceState *linkedsemi_jtagm_create(hwaddr base, qemu_irq irq,
                                     Object *target);

#endif /* HW_MISC_LINKEDSEMI_JTAGM_H */

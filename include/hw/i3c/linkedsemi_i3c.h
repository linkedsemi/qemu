/*
 * Linkedsemi I3C SDR-only controller
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef LINKEDSEMI_I3C_H
#define LINKEDSEMI_I3C_H

#include "hw/i3c/i3c.h"
#include "hw/sysbus.h"
#include "qemu/fifo8.h"
#include "qemu/fifo32.h"

#define TYPE_LINKEDSEMI_I3C "linkedsemi-i3c"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedsemiI3CState, LINKEDSEMI_I3C)

/*
 * Linkedsemi-specific I3C bus.  The IBI callbacks live on this bus subclass,
 * not on the generic TYPE_I3C_BUS class, so several controllers (including
 * mixed controller models) cannot overwrite each other's handlers.
 */
#define TYPE_LINKEDSEMI_I3C_BUS "linkedsemi-i3c-bus"

/**
 * linkedsemi_i3c_bus_create:
 * @parent: device that owns the bus
 * @name: bus name (also used to name the legacy I2C sub-bus)
 *
 * Create an I3C bus with the Linkedsemi IBI dispatch.
 *
 * Returns: the new I3C bus
 */
I3CBus *linkedsemi_i3c_bus_create(DeviceState *parent, const char *name);

#define LS_I3C_NR_REGS      (0x170 >> 2)
#define LS_I3C_FIFO_DEPTH   16

typedef enum LSI3CState {
    LS_I3C_IDLE,
    LS_I3C_WAIT_CR,          /* CFNFF asserted, waiting for a C-FIFO word */
    LS_I3C_TX,               /* private/I2C write data phase */
    LS_I3C_RX,               /* private/I2C read data phase */
    LS_I3C_CCC_TX,           /* broadcast/direct CCC payload from TX FIFO */
    LS_I3C_DAA_WAIT_ADDR,    /* ENTDAA: 8 bytes delivered, waiting for addr */
} LSI3CState;

struct LinkedsemiI3CState {
    SysBusDevice parent_obj;

    MemoryRegion mr;
    qemu_irq irq;
    I3CBus *i3c_bus;         /* externally supplied bus, NULL to create one */
    I3CBus *bus;             /* bus actually used */

    uint32_t regs[LS_I3C_NR_REGS];

    Fifo8 tx_fifo;
    Fifo8 rx_fifo;
    Fifo32 status_fifo;

    /* Latched EVR bits (FCF, ERRF, IBIF, CRF, HJF, RXTGTENDF). */
    uint32_t evr;
    /* Last status word (SR) and its message id. */
    uint32_t sr;
    uint32_t msg_mid;

    /* Current C-FIFO message. */
    uint32_t cur_cr;
    uint32_t xfer_count;
    uint16_t remaining;
    uint8_t addr;
    bool is_read;
    bool is_i2c;
    bool frame_open;
    bool ctrl_pending;
    bool abort_read;

    LSI3CState state;

    /* ENTDAA bookkeeping. */
    uint32_t daa_targets;

    uint8_t device_id;
};

/**
 * linkedsemi_i3c_create:
 * @addr: MMIO base address
 * @irq: controller interrupt line; may be NULL when the line is unused
 * @bus: bus from linkedsemi_i3c_bus_create(), or NULL to create one
 * @device_id: instance id used to name the bus when @bus is NULL
 *
 * Create, realize and map a Linkedsemi I3C controller.
 *
 * Returns: pointer to the created DeviceState
 */
DeviceState *linkedsemi_i3c_create(hwaddr addr, qemu_irq irq, I3CBus *bus,
                                   uint8_t device_id);

#endif /* LINKEDSEMI_I3C_H */

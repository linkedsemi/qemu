/*
 * Linkedsemi CMU910PIX SGPIO Master emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_GPIO_LINKEDSEMI_SGPIO_H
#define HW_GPIO_LINKEDSEMI_SGPIO_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"

#define TYPE_LINKEDSEMI_SGPIO "linkedsemi-sgpio"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedsemiSGPIOState, LINKEDSEMI_SGPIO)

/*
 * One instance owns 8 groups of 32 serial lanes, i.e. the 256 in/out pairs a
 * SGPIO master advertises.  Each group is one 32-bit frame, which the manual
 * splits into the four byte lanes sgpioN_data1..data4; every lane bit is a pin
 * pair whose output data is written through SGPIOx and whose input data is
 * read back from the same register.
 */
#define LINKEDSEMI_SGPIO_NR_GROUPS       8
#define LINKEDSEMI_SGPIO_LANES_PER_GROUP 32
#define LINKEDSEMI_SGPIO_NR_PINS \
    (LINKEDSEMI_SGPIO_NR_GROUPS * LINKEDSEMI_SGPIO_LANES_PER_GROUP)

#define LINKEDSEMI_SGPIO_MMIO_SIZE       0x1000
#define LINKEDSEMI_SGPIO_REG_END         0x124
#define LINKEDSEMI_GROUP_STRIDE          0x01C

/*
 * Per group register block: stride 0x1c, n = 0..7 addresses SGPIO1..SGPIO8
 * (UM V0.6 §3.42.2.1-§3.42.2.56).
 */
#define LINKEDSEMI_R_SGPIO_DATA(n)          (LINKEDSEMI_GROUP_STRIDE * (n) + 0x000)
#define LINKEDSEMI_R_SGPIO_INTR_EN(n)       (LINKEDSEMI_GROUP_STRIDE * (n) + 0x004)
#define LINKEDSEMI_R_SGPIO_INTR_TYPE0(n)    (LINKEDSEMI_GROUP_STRIDE * (n) + 0x008)
#define LINKEDSEMI_R_SGPIO_INTR_TYPE1(n)    (LINKEDSEMI_GROUP_STRIDE * (n) + 0x00c)
#define LINKEDSEMI_R_SGPIO_INTR_TYPE2(n)    (LINKEDSEMI_GROUP_STRIDE * (n) + 0x010)
#define LINKEDSEMI_R_SGPIO_STATUS(n)        (LINKEDSEMI_GROUP_STRIDE * (n) + 0x014)
#define LINKEDSEMI_R_SGPIO_REST_TOLERANT(n) (LINKEDSEMI_GROUP_STRIDE * (n) + 0x018)

/* Shared block */
#define LINKEDSEMI_R_SGPIO_CONFG            0x0e0

#define LINKEDSEMI_R_SGPIO_MASK(n)          (0x0e4 + 0x004 * (n))
#define LINKEDSEMI_R_SGPIO_READ_DATA(n)     (0x104 + 0x004 * (n))

/* 0x0e0: config */
REG32(LINKEDSEMI_SGPIO_CONFG, LINKEDSEMI_R_SGPIO_CONFG)
    FIELD(LINKEDSEMI_SGPIO_CONFG, EN,        0,  1)
    FIELD(LINKEDSEMI_SGPIO_CONFG, OP_MODE,   1,  1)
    FIELD(LINKEDSEMI_SGPIO_CONFG, NUM,       5,  6)
    FIELD(LINKEDSEMI_SGPIO_CONFG, CLOCK_DIV, 16, 16)

#define LINKEDSEMI_SGPIO_CONFG_WMASK                     \
    (R_LINKEDSEMI_SGPIO_CONFG_EN_MASK |                  \
     R_LINKEDSEMI_SGPIO_CONFG_OP_MODE_MASK |             \
     R_LINKEDSEMI_SGPIO_CONFG_NUM_MASK |                 \
     R_LINKEDSEMI_SGPIO_CONFG_CLOCK_DIV_MASK)

struct LinkedsemiSGPIOState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;
    /* one output line per lane: group n bit b drives out[n * 32 + b] */
    qemu_irq     out_pins[LINKEDSEMI_SGPIO_NR_PINS];

    /* SGPIOx is written as the output frame, read back as the input frame */
    uint32_t     out_data[LINKEDSEMI_SGPIO_NR_GROUPS];
    uint32_t     in_data[LINKEDSEMI_SGPIO_NR_GROUPS];

    uint32_t     intr_en[LINKEDSEMI_SGPIO_NR_GROUPS];
    uint32_t     int_type0[LINKEDSEMI_SGPIO_NR_GROUPS];
    uint32_t     int_type1[LINKEDSEMI_SGPIO_NR_GROUPS];
    uint32_t     int_type2[LINKEDSEMI_SGPIO_NR_GROUPS];
    /* write one to clear */
    uint32_t     irq_status[LINKEDSEMI_SGPIO_NR_GROUPS];
    uint32_t     rest_tolerant[LINKEDSEMI_SGPIO_NR_GROUPS];
    uint32_t     config;

    /*
     * Latch only: the manual types every field RW but describes it as
     * "Unused" (§3.42.2.58-§3.42.2.65), so a write reads back as written and
     * has no effect on the pin model.
     */
    uint32_t     mask[LINKEDSEMI_SGPIO_NR_GROUPS];

    /* SoC instance number: 0 = SGPIO_MST0, 1 = SGPIO_MST1 */
    uint8_t      device_id;

    /*
     * Optional passive observer: the on-SoC SGPIO monitor that snoops this
     * master's frames.  Set by the machine, not migrated.
     */
    struct LinkedsemiSGPIOMonitorState *monitor;
};

void linkedsemi_sgpio_set_monitor(DeviceState *dev, DeviceState *monitor);

DeviceState *linkedsemi_sgpio_create(hwaddr addr, qemu_irq irq,
                                     unsigned device_id);

#endif /* HW_GPIO_LINKEDSEMI_SGPIO_H */

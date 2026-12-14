/*
 * Linkedsemi GPIO controller emulation.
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

#ifndef HW_GPIO_LINKEDSEMI_GPIO_H
#define HW_GPIO_LINKEDSEMI_GPIO_H

#include "hw/sysbus.h"

#define TYPE_LINKEDSEMI_GPIO "linkedsemi-gpio"
OBJECT_DECLARE_SIMPLE_TYPE(LSGPIOState, LINKEDSEMI_GPIO)

#define LS_GPIO_NUM_PADS      254
#define LS_GPIO_MMIO_SIZE     0x1000
#define LS_GPIO_NUM_REGS      (LS_GPIO_MMIO_SIZE / 4)

typedef struct LSGPIOPinState {
    uint8_t ext_level;
    uint8_t ext_valid;
    uint8_t pad_level;
} LSGPIOPinState;

struct LSGPIOState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq ext0_irq;
    qemu_irq ext1_irq;

    qemu_irq gpio_out[LS_GPIO_NUM_PADS];

    uint32_t regs[LS_GPIO_NUM_REGS];

    LSGPIOPinState pins[LS_GPIO_NUM_PADS];
};

DeviceState *linkedsemi_gpio_create(hwaddr base, qemu_irq ext0,
                                    qemu_irq ext1);

#endif /* HW_GPIO_LINKEDSEMI_GPIO_H */

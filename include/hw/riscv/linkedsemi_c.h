/*
 * RISCV Linkedsemi C System emulation.
 *
 * Copyright (c) 2024 Alibaba Group. All rights reserved.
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
#include "qemu/osdep.h"
#include "exec/hwaddr.h"

enum {
    LINKEDSEMI_C_SRAM0,
    LINKEDSEMI_C_DRAM,
    LINKEDSEMI_C_PLIC,
    LINKEDSEMI_C_CLINT,
    LINKEDSEMI_C_UART12,
    LINKEDSEMI_C_EMMC,
    LINKEDSEMI_C_FWSPI,
    LINKEDSEMI_C_SPI0,
    LINKEDSEMI_C_SPI1,
    LINKEDSEMI_C_SPI2,
    LINKEDSEMI_C_AHB_DMA,
    LINKEDSEMI_C_SD0,
    LINKEDSEMI_C_AXI_DMA,
    LINKEDSEMI_C_CPU0_SYSCON,
    LINKEDSEMI_C_CPU1_SYSCON,
    LINKEDSEMI_C_PIPE_SYSCON,
    LINKEDSEMI_C_PCIE0_EP,
    LINKEDSEMI_C_TEST,
    LINKEDSEMI_C_RGMII0,
    LINKEDSEMI_C_SGMII0,
    LINKEDSEMI_C_ROM,
    LINKEDSEMI_C_SRAM2,
    LINKEDSEMI_C_AXI2SRAM,
    LINKEDSEMI_C_I2C0,
    LINKEDSEMI_C_I2C1,
    LINKEDSEMI_C_I2C2,
    LINKEDSEMI_C_I2C3,
    LINKEDSEMI_C_I2C4,
    LINKEDSEMI_C_I2C5,
    LINKEDSEMI_C_I2C6,
    LINKEDSEMI_C_I2C7,
    LINKEDSEMI_C_I2C8,
    LINKEDSEMI_C_I2C9,
    LINKEDSEMI_C_I2C10,
    LINKEDSEMI_C_I2C11,
    LINKEDSEMI_C_I2C12,
    LINKEDSEMI_C_I2C13,
    LINKEDSEMI_C_I2C14,
    LINKEDSEMI_C_I2C15,
    LINKEDSEMI_C_I3C0,
    LINKEDSEMI_C_I3C1,
    LINKEDSEMI_C_I3C2,
    LINKEDSEMI_C_I3C3,
    LINKEDSEMI_C_I3C4,
    LINKEDSEMI_C_I3C5,
    LINKEDSEMI_C_I3C6,
    LINKEDSEMI_C_I3C7,
    LINKEDSEMI_C_I3C8,
    LINKEDSEMI_C_I3C9,
    LINKEDSEMI_C_I3C10,
    LINKEDSEMI_C_I3C11,
    LINKEDSEMI_C_I3C12,
    LINKEDSEMI_C_I3C13,
    LINKEDSEMI_C_I3C14,
    LINKEDSEMI_C_I3C15,
    LINKEDSEMI_C_RTC,
    LINKEDSEMI_C_WDT0,
    LINKEDSEMI_C_WDT7,
    LINKEDSEMI_C_USB3_00,
    LINKEDSEMI_C_USB3_01,
    LINKEDSEMI_C_USB2_00,
    LINKEDSEMI_C_USB2_01,
    LINKEDSEMI_C_PWM,
    LINKEDSEMI_C_CAP,
    LINKEDSEMI_C_ADC0,
    LINKEDSEMI_C_ADC1,
    LINKEDSEMI_C_ADC2,
    LINKEDSEMI_C_JTAGM0,
    LINKEDSEMI_C_JTAGM1,
    LINKEDSEMI_C_VUSB0,
    LINKEDSEMI_C_VUSB1,
    LINKEDSEMI_C_SGPIO_MST0,
    LINKEDSEMI_C_SGPIO_MST1,
    LINKEDSEMI_C_TRNG,
    LINKEDSEMI_C_SGPIO_MON0,
    LINKEDSEMI_C_SGPIO_MON1,
    LINKEDSEMI_C_GPIO0,
    LINKEDSEMI_C_OTBN,
};

#define LINKEDSEMI_C_ACLINT_DEFAULT_TIMEBASE_FREQ 37037000

extern const MemMapEntry linkedsemi_c_memmap[];

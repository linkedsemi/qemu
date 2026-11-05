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
    LINKEDSEMI_C_SRAM = 0,
    LINKEDSEMI_C_DRAM = 1,
    LINKEDSEMI_C_PLIC = 2,
    LINKEDSEMI_C_CLINT = 3,
    LINKEDSEMI_C_UART12 = 4,
    LINKEDSEMI_C_SDHCI = 5,
    LINKEDSEMI_C_FWSPI = 6,
    LINKEDSEMI_C_AHB_DMA = 7,
    LINKEDSEMI_C_AXI_DMA = 8,
    LINKEDSEMI_C_MBOX0 = 9,
    LINKEDSEMI_C_VUART0 = 10,
    LINKEDSEMI_C_KCS = 11,
    LINKEDSEMI_C_CPU0_SYSCON = 12,
    LINKEDSEMI_C_CPU1_SYSCON = 13,
    LINKEDSEMI_C_PIPE_SYSCON = 14,
    LINKEDSEMI_C_PCIE0_EP = 15,
    LINKEDSEMI_C_TEST = 16,
    LINKEDSEMI_C_GMAC = 17,
    /* Matches timebase-frequency in the lsbmc_evk board DTS */
    LINKEDSEMI_C_ACLINT_DEFAULT_TIMEBASE_FREQ = 37037000,
};

extern const MemMapEntry linkedsemi_c_memmap[];

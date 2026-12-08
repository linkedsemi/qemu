/*
 * Linkedsemi CMU910PIX FAN Tachometer emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_LINKEDSEMI_FANTACH_H
#define HW_MISC_LINKEDSEMI_FANTACH_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"
#include "qemu/timer.h"

#define TYPE_LINKEDSEMI_TACH "linkedsemi-tach"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiTachState, LINKEDSEMI_TACH)

#define LINKEDSEMI_R_TACH_PRE_DIV       0x004
#define LINKEDSEMI_R_TACH_CNT_EN        0x008
#define LINKEDSEMI_R_TACH_INTR1_MSK     0x010
#define LINKEDSEMI_R_TACH_INTR1_CLR     0x014
#define LINKEDSEMI_R_TACH_INTR1_STT     0x018
#define LINKEDSEMI_R_TACH_INTR1_RAW     0x01c
#define LINKEDSEMI_R_TACH_INTR2_MSK     0x020
#define LINKEDSEMI_R_TACH_INTR2_CLR     0x024
#define LINKEDSEMI_R_TACH_INTR2_STT     0x028
#define LINKEDSEMI_R_TACH_INTR2_RAW     0x02c
#define LINKEDSEMI_R_TACH_CTRL(ch)      (0x030 + 4 * (ch))
#define LINKEDSEMI_R_TACH_HIGH(ch)      (0x070 + 8 * (ch))
#define LINKEDSEMI_R_TACH_LOW(ch)       (LINKEDSEMI_R_TACH_HIGH(ch) + 0x4)

#define LINKEDSEMI_TACH_NR_CHANNELS     16
#define LINKEDSEMI_TACH_CH_PER_BANK     8
#define LINKEDSEMI_TACH_MMIO_SIZE       0x1000     /* 4 KiB window */

#define LINKEDSEMI_TACH_CLK_HZ          37037000


/* 0x004: pre_div.  One capture tick is (pre_div + 1) APB clocks. */
REG32(LINKEDSEMI_TACH_PRE_DIV, LINKEDSEMI_R_TACH_PRE_DIV)
    FIELD(LINKEDSEMI_TACH_PRE_DIV, PRE_DIV, 0, 8)

/* 0x008: cnt_en.  bit0 gates the counter of every channel. */
REG32(LINKEDSEMI_TACH_CNT_EN, LINKEDSEMI_R_TACH_CNT_EN)
    FIELD(LINKEDSEMI_TACH_CNT_EN, CNT_EN, 0, 1)

/*
 * 0x010-0x02c: two interrupt banks of 24 bits, bank 1 for tach0-7 and bank 2
 * for tach8-15.  The manual names bank 2 bits relative to the bank (its
 * intr2_tach0_end is the end event of tach8), which is what the vendor driver
 * assumes as well.  Within a bank: bit n = end, bit n + 8 = high pulse error,
 * bit n + 16 = low pulse error.  All 24 bits of both banks exist.
 */
REG32(LINKEDSEMI_TACH_INTR1_MSK, LINKEDSEMI_R_TACH_INTR1_MSK)
    FIELD(LINKEDSEMI_TACH_INTR1_MSK, MSK, 0, 24)
REG32(LINKEDSEMI_TACH_INTR1_CLR, LINKEDSEMI_R_TACH_INTR1_CLR)
    FIELD(LINKEDSEMI_TACH_INTR1_CLR, CLR, 0, 24)
REG32(LINKEDSEMI_TACH_INTR1_STT, LINKEDSEMI_R_TACH_INTR1_STT)
    FIELD(LINKEDSEMI_TACH_INTR1_STT, STT, 0, 24)
REG32(LINKEDSEMI_TACH_INTR1_RAW, LINKEDSEMI_R_TACH_INTR1_RAW)
    FIELD(LINKEDSEMI_TACH_INTR1_RAW, RAW, 0, 24)
REG32(LINKEDSEMI_TACH_INTR2_MSK, LINKEDSEMI_R_TACH_INTR2_MSK)
    FIELD(LINKEDSEMI_TACH_INTR2_MSK, MSK, 0, 24)
REG32(LINKEDSEMI_TACH_INTR2_CLR, LINKEDSEMI_R_TACH_INTR2_CLR)
    FIELD(LINKEDSEMI_TACH_INTR2_CLR, CLR, 0, 24)
REG32(LINKEDSEMI_TACH_INTR2_STT, LINKEDSEMI_R_TACH_INTR2_STT)
    FIELD(LINKEDSEMI_TACH_INTR2_STT, STT, 0, 24)
REG32(LINKEDSEMI_TACH_INTR2_RAW, LINKEDSEMI_R_TACH_INTR2_RAW)
    FIELD(LINKEDSEMI_TACH_INTR2_RAW, RAW, 0, 24)

#define LINKEDSEMI_TACH_INTR_BANK_MASK      0xffffffu
#define LINKEDSEMI_TACH_INTR_END(ch)        \
        BIT((ch) % LINKEDSEMI_TACH_CH_PER_BANK)
#define LINKEDSEMI_TACH_INTR_ERR_HIGH(ch)   \
        BIT((ch) % LINKEDSEMI_TACH_CH_PER_BANK + 8)
#define LINKEDSEMI_TACH_INTR_ERR_LOW(ch)    \
        BIT((ch) % LINKEDSEMI_TACH_CH_PER_BANK + 16)


#define LINKEDSEMI_TACH_CTRL_EN         BIT(0)   /* high active */
#define LINKEDSEMI_TACH_CTRL_MODE       BIT(1)   /* 0: low+high, 1: high+low */
#define LINKEDSEMI_TACH_CTRL_WMASK      \
        (LINKEDSEMI_TACH_CTRL_EN | LINKEDSEMI_TACH_CTRL_MODE)

/* The capture counter is 16 bit: wider pulses are an error (UM p.4010). */
#define LINKEDSEMI_TACH_MAX_TICKS       0xffff
#define LINKEDSEMI_TACH_FAN_PULSES      2
/* fixed, triggering interrupt every 10ms */
#define LINKEDSEMI_TACH_SAMPLE_NS       (10 * SCALE_MS)

/*
 * Synthetic fan duty cycle, in percent of one tach pulse (50 = square wave).
 * 0 and 100 would leave a zero width half pulse, so both are rejected.
 */
#define LINKEDSEMI_TACH_FAN_DUTY_DEFAULT 50
#define LINKEDSEMI_TACH_FAN_DUTY_MIN    1
#define LINKEDSEMI_TACH_FAN_DUTY_MAX    99

/* The typedef comes from OBJECT_DECLARE_SIMPLE_TYPE above. */
struct LinkedSemiTachState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;
    QEMUTimer    *timer;     /* periodic sample, one for 16 channels */

    uint8_t      pre_div;   /* pre_div 7:0 */
    bool         cnt_en;    /* cnt_en bit0 */
    uint32_t     intr_msk[2];
    uint32_t     intr_raw[2];   /* sticky, cleared through intrN_clr */

    uint32_t     ctrl[LINKEDSEMI_TACH_NR_CHANNELS];
    uint16_t     high[LINKEDSEMI_TACH_NR_CHANNELS];  /* in tick units */
    uint16_t     low[LINKEDSEMI_TACH_NR_CHANNELS];

    uint32_t     clk_freq;  /* APB clock tick rate, in Hz */
    uint32_t     fan_rpm;   /* synthetic tach signal, 0 = no fan attached */
    uint32_t     fan_duty;  /* synthetic duty cycle, in percent (1..99) */
};

DeviceState *linkedsemi_tach_create(hwaddr addr, qemu_irq irq);

#endif /* HW_MISC_LINKEDSEMI_FANTACH_H */

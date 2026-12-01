/*
 * Linkedsemi CMU910PIX independent watchdog (IWDG / WDT) emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_WATCHDOG_LINKEDSEMI_WDT_H
#define HW_WATCHDOG_LINKEDSEMI_WDT_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"

#define TYPE_LINKEDSEMI_WDT "linkedsemi-wdt"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiWDTState, LINKEDSEMI_WDT)

#define LINKEDSEMI_R_WDT_LOAD      0x000
#define LINKEDSEMI_R_WDT_CTRL      0x004
#define LINKEDSEMI_R_WDT_CNT       0x008
#define LINKEDSEMI_R_WDT_INTR      0x00c

#define LINKEDSEMI_WDT_NR_REGS     4
#define LINKEDSEMI_WDT_MMIO_SIZE   0x1000

/* clk_cpll_32k, the low speed clock the WDT is meant to run from. */
/* TODO: confirm against the hardware */
#define LINKEDSEMI_WDT_CLK_HZ      32768

/*
 * wdt_load resets to 0 (UM 3.29) and the counter is reloaded from it on
 * every underflow, so a zero load is treated as this many ticks: the
 * shortest period the counter can have.
 */
#define LINKEDSEMI_WDT_MIN_LOAD    1U

/* 0x000: wdt_load - counter reload value */
REG32(LINKEDSEMI_WDT_LOAD, LINKEDSEMI_R_WDT_LOAD)
    FIELD(LINKEDSEMI_WDT_LOAD, WDT_LOAD, 0, 32)

/* 0x004: wdt_ctrl */
REG32(LINKEDSEMI_WDT_CTRL, LINKEDSEMI_R_WDT_CTRL)
    FIELD(LINKEDSEMI_WDT_CTRL, WDT_EN,       0, 1)
    FIELD(LINKEDSEMI_WDT_CTRL, WDT_RST_EN,   1, 1)
    FIELD(LINKEDSEMI_WDT_CTRL, WDT_INTR_CLR, 2, 1)  /* reset 0x1 */
    FIELD(LINKEDSEMI_WDT_CTRL, WDT_CNT_CLR,  3, 1)  /* W1T, reads back 0 */

/* 0x008: wdt_cnt - current counter value (read only, reset 0xffffffff) */
REG32(LINKEDSEMI_WDT_CNT, LINKEDSEMI_R_WDT_CNT)
    FIELD(LINKEDSEMI_WDT_CNT, WDT_CNT, 0, 32)

/* 0x00c: wdt_intr - interrupt status (read only) */
REG32(LINKEDSEMI_WDT_INTR, LINKEDSEMI_R_WDT_INTR)
    FIELD(LINKEDSEMI_WDT_INTR, WDT_INTR, 0, 1)

/*
 * Two-stage watchdog state machine (see linkedsemi_wdt.c for the events):
 *
 *   DISABLED        wdt_en = 0, timer stopped
 *   RUNNING         counting down, no unserviced underflow
 *   FIRST_TIMEOUT   one underflow seen: interrupt raised, counter reloaded
 *                   and still counting; the next underflow ends the grace
 *   RESET_TRIGGERED second underflow with wdt_rst_en: the watchdog action
 *                   has been requested and the timer is stopped
 */
typedef enum LinkedSemiWDTPhase {
    LINKEDSEMI_WDT_DISABLED,
    LINKEDSEMI_WDT_RUNNING,
    LINKEDSEMI_WDT_FIRST_TIMEOUT,
    LINKEDSEMI_WDT_RESET_TRIGGERED,
} LinkedSemiWDTPhase;

struct LinkedSemiWDTState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;
    uint32_t     reg[LINKEDSEMI_WDT_NR_REGS];

    QEMUTimer    *timer;        /* next underflow, QEMU_CLOCK_VIRTUAL */
    uint32_t     clk_freq;      /* counter tick rate, in Hz */
    LinkedSemiWDTPhase phase;
};

DeviceState *linkedsemi_wdt_create(hwaddr addr, qemu_irq irq);

#endif

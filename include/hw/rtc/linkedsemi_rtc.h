/*
 * Linkedsemi Real Time Clock (CMU910PIX) emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_RTC_LINKEDSEMI_RTC_H
#define HW_RTC_LINKEDSEMI_RTC_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"

#define TYPE_LINKEDSEMI_RTC "linkedsemi-rtc"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiRTCState, LINKEDSEMI_RTC)

/*
 * Register offsets, CMU910PIX UM V0.6 3.30.2.1-2.7, p.3922-3924.
 * The block decodes a 4 KiB window but only 0x000-0x018 is implemented.
 * If not mentioned, reset will be 0x0.
 *
 * Field encoding (UM 3.30: seconds 0-59, minutes 0-59, hours 0-23,
 * days 1-28/29/30/31, month 1-12, year): sec/min/hour are 0-based, day and
 * month are 1-based (day 0 is meaningless), year is the 8-bit offset from
 * 2000 (i.e. 2026 -> 26).
 */
#define LINKEDSEMI_R_RTC_CTRL      0x000
#define LINKEDSEMI_R_RTC_CALIB     0x004
#define LINKEDSEMI_R_RTC_SET_TGT0  0x008
#define LINKEDSEMI_R_RTC_SET_TGT1  0x00c
#define LINKEDSEMI_R_RTC_CUR0      0x010
#define LINKEDSEMI_R_RTC_CUR1      0x014
#define LINKEDSEMI_R_RTC_INTR      0x018

#define LINKEDSEMI_RTC_NR_REGS     7
#define LINKEDSEMI_RTC_MMIO_SIZE   0x1000

/* 0x000: RTC control */
REG32(LINKEDSEMI_RTC_CTRL, LINKEDSEMI_R_RTC_CTRL)
    FIELD(LINKEDSEMI_RTC_CTRL, RTC_EN, 0, 1)        /* rtc_en */
    FIELD(LINKEDSEMI_RTC_CTRL, CALIB_EN, 1, 1)      /* 1 Hz calib on */
    FIELD(LINKEDSEMI_RTC_CTRL, RTC_ALARM_EN, 2, 1)  /* alarm irq en */
    FIELD(LINKEDSEMI_RTC_CTRL, SET_TGGL, 3, 1)      /* load SET->CUR */
    FIELD(LINKEDSEMI_RTC_CTRL, INTR_CLR, 4, 1)      /* w1c, reset 1 */

/* 0x004: calibration */
REG32(LINKEDSEMI_RTC_CALIB, LINKEDSEMI_R_RTC_CALIB)
    FIELD(LINKEDSEMI_RTC_CALIB, CYC_1HZ_M1, 0, 20)  /* cyc_1hz_m1 */
    FIELD(LINKEDSEMI_RTC_CALIB, CALIB_CYC, 24, 8)   /* calib_cyc */

/* 0x008: set target time, low part */
REG32(LINKEDSEMI_RTC_SET_TGT0, LINKEDSEMI_R_RTC_SET_TGT0)
    FIELD(LINKEDSEMI_RTC_SET_TGT0, SEC, 0, 6)
    FIELD(LINKEDSEMI_RTC_SET_TGT0, MIN, 8, 6)
    FIELD(LINKEDSEMI_RTC_SET_TGT0, HOUR, 16, 5)
    FIELD(LINKEDSEMI_RTC_SET_TGT0, DAY, 24, 5)

/* 0x00c: set target time, high part */
REG32(LINKEDSEMI_RTC_SET_TGT1, LINKEDSEMI_R_RTC_SET_TGT1)
    FIELD(LINKEDSEMI_RTC_SET_TGT1, WEEK, 0, 3)
    FIELD(LINKEDSEMI_RTC_SET_TGT1, MON, 4, 4)
    FIELD(LINKEDSEMI_RTC_SET_TGT1, YEAR, 8, 8)

/* 0x010: current time, low part (read-only, reset 0x01010101) */
REG32(LINKEDSEMI_RTC_CUR0, LINKEDSEMI_R_RTC_CUR0)
    FIELD(LINKEDSEMI_RTC_CUR0, SEC, 0, 6)
    FIELD(LINKEDSEMI_RTC_CUR0, MIN, 8, 6)
    FIELD(LINKEDSEMI_RTC_CUR0, HOUR, 16, 5)
    FIELD(LINKEDSEMI_RTC_CUR0, DAY, 24, 5)

/* 0x014: current time, high part (read-only, reset 0x00000111) */
REG32(LINKEDSEMI_RTC_CUR1, LINKEDSEMI_R_RTC_CUR1)
    FIELD(LINKEDSEMI_RTC_CUR1, WEEK, 0, 3)
    FIELD(LINKEDSEMI_RTC_CUR1, MON, 4, 4)
    FIELD(LINKEDSEMI_RTC_CUR1, YEAR, 8, 8)

/* 0x018: interrupt status (read-only) */
REG32(LINKEDSEMI_RTC_INTR, LINKEDSEMI_R_RTC_INTR)
    FIELD(LINKEDSEMI_RTC_INTR, INTR, 0, 1)

struct LinkedSemiRTCState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;

    uint32_t     reg[LINKEDSEMI_RTC_NR_REGS];
    QEMUTimer    *timer;

    int64_t      diff;          /* guest time = rtc_clock + diff (s) */
    int64_t      frozen_diff;   /* guest time at rtc_en 1->0, host ref */

    bool         rtc_enabled;
    bool         rtc_alarm_enabled;
    bool         calib_enabled;  /* TODO: calibration not modelled */
};

DeviceState *linkedsemi_rtc_create(hwaddr addr, qemu_irq irq);

#endif

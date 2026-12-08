/*
 * Linkedsemi CMU910PIX FAN PWM emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_LINKEDSEMI_FANPWM_H
#define HW_MISC_LINKEDSEMI_FANPWM_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"
#include "qemu/timer.h"

#define TYPE_LINKEDSEMI_PWM "linkedsemi-pwm"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiPWMState, LINKEDSEMI_PWM)

/* Offsets inside one pwmN_cyc/high/num group (16 bytes apart). */
#define LINKEDSEMI_PWM_PARAM_STRIDE  0x10
#define LINKEDSEMI_PWM_PARAM_CYC     0x0
#define LINKEDSEMI_PWM_PARAM_HIGH    0x4
#define LINKEDSEMI_PWM_PARAM_NUM     0x8
#define LINKEDSEMI_PWM_PARAM_HOLE    0xc    /* no register in UM 3.32.2 */

#define LINKEDSEMI_R_PWM_EN          0x000
#define LINKEDSEMI_R_PWM_PRE_DIV     0x004
#define LINKEDSEMI_R_PWM_INTR_MSK    0x010
#define LINKEDSEMI_R_PWM_INTR_CLR    0x014
#define LINKEDSEMI_R_PWM_INTR_STT    0x018
#define LINKEDSEMI_R_PWM_INTR_RAW    0x01c
#define LINKEDSEMI_R_PWM_CTRL(ch)    (0x020 + 4 * (ch))

/*
 * 0x008 / 0x00c: UM 3.32.2 defines no register here, the locations read as 0
 * and writes are dropped.  Accessing them is legal (an unimplemented hole),
 * so it is logged with LOG_UNIMP rather than LOG_GUEST_ERROR.
 */
#define LINKEDSEMI_R_PWM_HOLE0       0x008
#define LINKEDSEMI_R_PWM_HOLE1       0x00c
#define LINKEDSEMI_R_PWM_CYC(ch)     (0x060 + \
                                      LINKEDSEMI_PWM_PARAM_STRIDE * (ch))
#define LINKEDSEMI_R_PWM_HIGH(ch)    (LINKEDSEMI_R_PWM_CYC(ch) + \
                                      LINKEDSEMI_PWM_PARAM_HIGH)
#define LINKEDSEMI_R_PWM_NUM(ch)     (LINKEDSEMI_R_PWM_CYC(ch) + \
                                      LINKEDSEMI_PWM_PARAM_NUM)

#define LINKEDSEMI_PWM_NR_CHANNELS   16
#define LINKEDSEMI_PWM_MMIO_SIZE     0x1000     /* 4 KiB window */

/*
 * pwm_apb_clk (CMU910 UM V0.6 3.1, p.161).  The CRG block that produces it is
 * not modelled, so the rate stays a constant: it matches the machine timebase
 * (LINKEDSEMI_C_ACLINT_DEFAULT_TIMEBASE_FREQ) and is exported to the guest as
 * the "clock-frequency" device tree property.
 */
#define LINKEDSEMI_PWM_CLK_HZ       37037000

/*
 * 0x000: pwm_en.  Bits 15:0 are the per channel enables; bits 31:16 are a
 * write only disable strobe (write 1 to bit 16 + n to clear enable n).  The
 * strobe reads back as 0.
 */
REG32(LINKEDSEMI_PWM_EN, LINKEDSEMI_R_PWM_EN)
    FIELD(LINKEDSEMI_PWM_EN, CH_EN,  0, 16)
    FIELD(LINKEDSEMI_PWM_EN, CH_DIS, 16, 16)

/* 0x004: pwm_pre_div.  The division factor is pwm_pre_div + 1. */
REG32(LINKEDSEMI_PWM_PRE_DIV, LINKEDSEMI_R_PWM_PRE_DIV)
    FIELD(LINKEDSEMI_PWM_PRE_DIV, PWM_PRE_DIV, 0, 8)

/* 0x010: intr_msk, one bit per interrupt source. */
REG32(LINKEDSEMI_PWM_INTR_MSK, LINKEDSEMI_R_PWM_INTR_MSK)
    FIELD(LINKEDSEMI_PWM_INTR_MSK, INTR_MSK, 0, 32)

/* 0x014: intr_clr, write 1 to clear the matching intr_raw bit; reads 0. */
REG32(LINKEDSEMI_PWM_INTR_CLR, LINKEDSEMI_R_PWM_INTR_CLR)
    FIELD(LINKEDSEMI_PWM_INTR_CLR, INTR_CLR, 0, 32)

/*
 * 0x018: intr_stt = intr_raw & intr_msk.  pwm0 is shown as the layout
 * example; bit 2n is the start and bit 2n + 1 the end interrupt of channel n.
 */
REG32(LINKEDSEMI_PWM_INTR_STT, LINKEDSEMI_R_PWM_INTR_STT)
    FIELD(LINKEDSEMI_PWM_INTR_STT, INTR_PWM0_START, 0, 1)
    FIELD(LINKEDSEMI_PWM_INTR_STT, INTR_PWM0_END, 1, 1)
#define LINKEDSEMI_PWM_INTR_STT_INTR_START(ch)   BIT((ch) * 2)
#define LINKEDSEMI_PWM_INTR_STT_INTR_END(ch)     BIT((ch) * 2 + 1)
#define LINKEDSEMI_PWM_INTR_STT_CH_MASK(ch)      \
        (LINKEDSEMI_PWM_INTR_STT_INTR_START(ch) | \
         LINKEDSEMI_PWM_INTR_STT_INTR_END(ch))

/* 0x01c: intr_raw, sticky raw status. */
REG32(LINKEDSEMI_PWM_INTR_RAW, LINKEDSEMI_R_PWM_INTR_RAW)
    FIELD(LINKEDSEMI_PWM_INTR_RAW, INTR_RAW, 0, 32)

/* 0x020-0x05c: pwmN_ctrl */
REG32(LINKEDSEMI_PWM_PWM0_CTRL, 0x020)
    FIELD(LINKEDSEMI_PWM0_PWM_CTRL, DMA_EN, 0, 1)
    FIELD(LINKEDSEMI_PWM0_PWM_CTRL, MODE,   1, 1)
    FIELD(LINKEDSEMI_PWM0_PWM_CTRL, CMP,    2, 1)
    FIELD(LINKEDSEMI_PWM0_PWM_CTRL, POL,    3, 1)
#define A_LINKEDSEMI_PWM_PWM15_CTRL  LINKEDSEMI_R_PWM_CTRL(15)
#define LINKEDSEMI_PWM_CTRL_WMASK    0xfu

/* 0x060-0x15c: pwmN_cyc + pwmN_high + pwmN_num (16 bytes per channel) */
REG32(LINKEDSEMI_PWM_PWM0_CYC,  0x060)
    FIELD(LINKEDSEMI_PWM_PWM0_CYC,  PWM0_CYC,  0, 16)
REG32(LINKEDSEMI_PWM_PWM0_HIGH, 0x064)
    FIELD(LINKEDSEMI_PWM_PWM0_HIGH, PWM0_HIGH, 0, 16)
REG32(LINKEDSEMI_PWM_PWM0_NUM,  0x068)
    FIELD(LINKEDSEMI_PWM_PWM0_NUM,  PWM0_NUM,  0, 8)


typedef struct LinkedSemiPWMChannel {
    LinkedSemiPWMState *parent;
    unsigned  index;

    uint32_t  ctrl;         /* dma_en, mode, cmp, pol; only mode is modelled */
    uint16_t  cyc;          /* 16 bit, period in prescaled clocks */
    uint16_t  high;         /* 16 bit, output level comparison value */
    uint8_t   num;          /* 8 bit, one start interrupt every num cycles */

    QEMUTimer *timer;       /* start interrupt cadence */
    int64_t   period_ns;    /* current start interrupt period, 0 = idle */
    bool      running;
} LinkedSemiPWMChannel;

struct LinkedSemiPWMState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;

    uint32_t     en;         /* pwm_en bits 15:0 */
    uint8_t      pre_div;    /* pwm_pre_div 7:0 */
    uint32_t     intr_msk;   /* intr_msk 31:0 */
    uint32_t     intr_raw;   /* sticky, cleared through intr_clr */
                             /* intr_stt = intr_raw & intr_msk */
    uint32_t     clk_freq;   /* pwm_apb_clk tick rate, in Hz */

    LinkedSemiPWMChannel ch[LINKEDSEMI_PWM_NR_CHANNELS];
};

DeviceState *linkedsemi_pwm_create(hwaddr addr, qemu_irq irq);

#endif

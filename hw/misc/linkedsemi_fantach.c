/*
 * Linkedsemi CMU910PIX FAN Tachometer emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qemu/timer.h"
#include "qapi/error.h"
#include "hw/misc/linkedsemi_fantach.h"
#include "hw/qdev-properties.h"
#include "hw/irq.h"

#include "trace.h"

/*
 * What is modelled
 * ----------------
 * Every register (58 registers plus the holes), the two 24-bit interrupt
 * banks and the single level sensitive interrupt line (PLIC 130).
 *
 * The tachometer inputs have no pin in QEMU, so the capture hardware is
 * replaced by a synthetic fan: with "fan-rpm" set, one timer samples every
 * enabled channel once per LINKEDSEMI_TACH_SAMPLE_NS and loads what the
 * hardware would have captured from a fan of that speed, split according to
 * "fan-duty" (percentage of one pulse spent high, 50 = square wave):
 *
 *   total = (60 * clk_freq / (pre_div + 1)) / (rpm * pulses per rotation)
 *   high  = total * fan_duty / 100
 *   low   = total - high
 *
 * and raises the "end" interrupt of the channel.  A half pulse wider than
 * 0xffff ticks saturates the register and raises err_high / err_low instead;
 * end and err are mutually exclusive for one sample.  Interrupts only ever
 * come from the timer callback, never from the MMIO write that enabled a
 * channel.
 *
 * Why a free running sample instead of one shot: the vendor driver enables the
 * channels once at probe time and afterwards only unmasks the interrupt of one
 * channel per fanN_input read, so something must refresh the raw bit for every
 * read.  The raw bit is sticky and the driver masks a channel off after each
 * capture, so sampling while nobody listens cannot cause an interrupt storm.
 *
 * fan_duty does not change the RPM the guest computes: the driver only sums
 * tachN_high + tachN_low, and that sum is the pulse period either way.
 *
 * With fan-rpm = 0 (the default) nothing is ever captured, which is what a
 * board without a fan looks like: the vendor driver times out after one second
 * and hwmon reports -EAGAIN.
 *
 * Assumptions, all flagged in docs/system/riscv/cmu910-fantach.md:
 *   - intrN_stt is the masked status (raw & msk); the driver masks a channel
 *     off after each capture and would otherwise see stale error bits.
 *   - cnt_en bit0 gates all 16 channels; the manual text only mentions
 *     tach0-7 because it predates the 16 channel layout.
 *   - tach_mode is stored but not interpreted.
 *   - a pulse of exactly 0xffff ticks is valid, err starts at 0x10000.
 */

/* ==== helper function ==== */
static void linkedsemi_tach_update_irq(LinkedSemiTachState *s)
{
    uint32_t stt = (s->intr_raw[0] & s->intr_msk[0]) |
                   (s->intr_raw[1] & s->intr_msk[1]);

    qemu_set_irq(s->irq, stt != 0);
}

static bool linkedsemi_tach_active(LinkedSemiTachState *s, unsigned ch_idx)
{
    return (s->cnt_en & 1) && (s->ctrl[ch_idx] & LINKEDSEMI_TACH_CTRL_EN);
}

/* (Re)arm the signal of one channel, or stop it. */
static void linkedsemi_tach_update_timer(LinkedSemiTachState *s)
{
    bool any = false;
    unsigned ch_idx;

    for (ch_idx = 0; ch_idx < LINKEDSEMI_TACH_NR_CHANNELS; ch_idx++) {
        any |= linkedsemi_tach_active(s, ch_idx);
    }

    if (s->fan_rpm && any) {
        /* keep the running phase: unrelated writes must not delay it */
        if (!timer_pending(s->timer)) {
            timer_mod(s->timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                                LINKEDSEMI_TACH_SAMPLE_NS);
        }
    } else {
        timer_del(s->timer);
    }
}

/* Timer callback: one capture of every enabled channel. */
static void linkedsemi_tach_sample_cb(void *opaque)
{
    LinkedSemiTachState *s = LINKEDSEMI_TACH(opaque);
    uint16_t high_reg, low_reg;
    uint64_t total, high, low;
    bool err_high, err_low;
    unsigned ch_idx;

    if (!s->fan_rpm) {
        return;
    }

    /*
     * Length of one whole tach pulse (high + low) in tick units, then split it
     * according to fan_duty.  low takes the remainder so that high + low is
     * always exactly total, whatever the rounding does.
     */
    total = 60ULL * s->clk_freq /
            ((uint64_t)s->fan_rpm * LINKEDSEMI_TACH_FAN_PULSES *
             (s->pre_div + 1));
    total = MAX(total, 1ULL);
    high = total * s->fan_duty / 100;
    low = total - high;

    /* Each half pulse must fit the 16 bit capture counter on its own. */
    err_high = high > LINKEDSEMI_TACH_MAX_TICKS;
    err_low = low > LINKEDSEMI_TACH_MAX_TICKS;
    high_reg = err_high ? LINKEDSEMI_TACH_MAX_TICKS : (uint16_t)high;
    low_reg = err_low ? LINKEDSEMI_TACH_MAX_TICKS : (uint16_t)low;

    for (ch_idx = 0; ch_idx < LINKEDSEMI_TACH_NR_CHANNELS; ch_idx++) {
        unsigned bank = ch_idx / LINKEDSEMI_TACH_CH_PER_BANK;

        if (!linkedsemi_tach_active(s, ch_idx)) {
            continue;
        }

        s->high[ch_idx] = high_reg;
        s->low[ch_idx] = low_reg;

        if (err_high || err_low) {
            /*
             * A half pulse too wide for the counter is an error, and replaces
             * the end event of this sample.
             */
            if (err_high) {
                s->intr_raw[bank] |= LINKEDSEMI_TACH_INTR_ERR_HIGH(ch_idx);
            }
            if (err_low) {
                s->intr_raw[bank] |= LINKEDSEMI_TACH_INTR_ERR_LOW(ch_idx);
            }
        } else {
            s->intr_raw[bank] |= LINKEDSEMI_TACH_INTR_END(ch_idx);
        }
    }

    linkedsemi_tach_update_irq(s);
    linkedsemi_tach_update_timer(s);    /* arm the next sample */
}

/*
 * Create one FAN_TACH instance, map its 4 KiB register window at @addr and
 * wire the single interrupt line to @irq.
 */
DeviceState *linkedsemi_tach_create(hwaddr addr, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_TACH);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}


/* ==== MMIO ==== */
static uint64_t linkedsemi_tach_read(void *opaque, hwaddr offset, unsigned size)
{
    LinkedSemiTachState *s = LINKEDSEMI_TACH(opaque);
    unsigned ch_idx;

    if (offset >= LINKEDSEMI_TACH_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds read at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return 0;
    }

    /* 1. global registers */
    switch (offset) {
    case LINKEDSEMI_R_TACH_PRE_DIV:
        return s->pre_div;
    case LINKEDSEMI_R_TACH_CNT_EN:
        return s->cnt_en;
    case LINKEDSEMI_R_TACH_INTR1_MSK:
        return s->intr_msk[0];
    case LINKEDSEMI_R_TACH_INTR2_MSK:
        return s->intr_msk[1];
    case LINKEDSEMI_R_TACH_INTR1_CLR:
    case LINKEDSEMI_R_TACH_INTR2_CLR:
        return 0;       /* write only strobe */
    case LINKEDSEMI_R_TACH_INTR1_STT:
        return s->intr_raw[0] & s->intr_msk[0];
    case LINKEDSEMI_R_TACH_INTR2_STT:
        return s->intr_raw[1] & s->intr_msk[1];
    case LINKEDSEMI_R_TACH_INTR1_RAW:
        return s->intr_raw[0];
    case LINKEDSEMI_R_TACH_INTR2_RAW:
        return s->intr_raw[1];
    }

    /* 2. control registers: tachN_ctrl (0x030 ~ 0x06c) */
    if (offset >= LINKEDSEMI_R_TACH_CTRL(0) &&
        offset <= LINKEDSEMI_R_TACH_CTRL(LINKEDSEMI_TACH_NR_CHANNELS - 1)) {
        return s->ctrl[(offset - LINKEDSEMI_R_TACH_CTRL(0)) / 4];
    }

    /* 3. captured registers: tachN_high / tachN_low (0x070 ~ 0x0ec) */
    if (offset >= LINKEDSEMI_R_TACH_HIGH(0) &&
        offset <= LINKEDSEMI_R_TACH_LOW(LINKEDSEMI_TACH_NR_CHANNELS - 1)) {
        ch_idx = (offset - LINKEDSEMI_R_TACH_HIGH(0)) / 8;
        if ((offset - LINKEDSEMI_R_TACH_HIGH(0)) % 8) {
            return s->low[ch_idx];
        }
        return s->high[ch_idx];
    }

    qemu_log_mask(LOG_GUEST_ERROR,
                  "%s: Bad offset 0x%04" HWADDR_PRIx "\n", __func__, offset);
    return 0;
}

static void linkedsemi_tach_write(void *opaque, hwaddr offset,
                                  uint64_t value, unsigned size)
{
    LinkedSemiTachState *s = LINKEDSEMI_TACH(opaque);
    unsigned bank;

    if (offset >= LINKEDSEMI_TACH_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds write at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return;
    }

    /* 1. global registers */
    switch (offset) {
    case LINKEDSEMI_R_TACH_PRE_DIV:
        s->pre_div = FIELD_EX32(value, LINKEDSEMI_TACH_PRE_DIV, PRE_DIV);
        return;
    case LINKEDSEMI_R_TACH_CNT_EN:
        s->cnt_en = FIELD_EX32(value, LINKEDSEMI_TACH_CNT_EN, CNT_EN);
        linkedsemi_tach_update_timer(s);
        return;
    case LINKEDSEMI_R_TACH_INTR1_MSK:
    case LINKEDSEMI_R_TACH_INTR2_MSK:
        bank = (offset == LINKEDSEMI_R_TACH_INTR2_MSK);
        s->intr_msk[bank] = value & LINKEDSEMI_TACH_INTR_BANK_MASK;
        linkedsemi_tach_update_irq(s);
        return;
    case LINKEDSEMI_R_TACH_INTR1_CLR:
    case LINKEDSEMI_R_TACH_INTR2_CLR:
        bank = (offset == LINKEDSEMI_R_TACH_INTR2_CLR);
        s->intr_raw[bank] &= ~(uint32_t)value;
        linkedsemi_tach_update_irq(s);
        return;
    }

    /* 2. control registers: tachN_ctrl (0x030 ~ 0x06c) */
    if (offset >= LINKEDSEMI_R_TACH_CTRL(0) &&
        offset <= LINKEDSEMI_R_TACH_CTRL(LINKEDSEMI_TACH_NR_CHANNELS - 1)) {
        s->ctrl[(offset - LINKEDSEMI_R_TACH_CTRL(0)) / 4] =
            value & LINKEDSEMI_TACH_CTRL_WMASK;
        linkedsemi_tach_update_timer(s);
        return;
    }

    /* 3. captured registers: tachN_high / tachN_low (0x070 ~ 0x0ec) */
    if (offset >= LINKEDSEMI_R_TACH_HIGH(0) &&
        offset <= LINKEDSEMI_R_TACH_LOW(LINKEDSEMI_TACH_NR_CHANNELS - 1)) {
        qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: write to read-only or bad offset 0x%04"
                          HWADDR_PRIx "\n", __func__, offset);
    }
}

/* MMIO entry points: trace every access, then dispatch to the register file. */
static uint64_t linkedsemi_tach_mmio_read(void *opaque, hwaddr offset,
                                          unsigned size)
{
    uint32_t value = linkedsemi_tach_read(opaque, offset, size);

    trace_linkedsemi_tach_read(offset, value);
    return value;
}

static void linkedsemi_tach_mmio_write(void *opaque, hwaddr offset,
                                       uint64_t value, unsigned size)
{
    trace_linkedsemi_tach_write(offset, (uint32_t)value);
    linkedsemi_tach_write(opaque, offset, value, size);
}

static const MemoryRegionOps linkedsemi_tach_ops = {
    .read = linkedsemi_tach_mmio_read,
    .write = linkedsemi_tach_mmio_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/* ==== QOM ==== */
static void linkedsemi_tach_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedSemiTachState *s = LINKEDSEMI_TACH(dev);

    if (!s->clk_freq) {
        error_setg(errp, "linkedsemi-tach: clock-frequency must be set");
        return;
    }
    if (s->fan_duty < LINKEDSEMI_TACH_FAN_DUTY_MIN ||
        s->fan_duty > LINKEDSEMI_TACH_FAN_DUTY_MAX) {
        error_setg(errp, "linkedsemi-tach: fan-duty must be %d..%d percent",
                   LINKEDSEMI_TACH_FAN_DUTY_MIN,
                   LINKEDSEMI_TACH_FAN_DUTY_MAX);
        return;
    }

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_tach_ops, s,
                          TYPE_LINKEDSEMI_TACH, LINKEDSEMI_TACH_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, linkedsemi_tach_sample_cb, s);
}

static void linkedsemi_tach_unrealize(DeviceState *dev)
{
    timer_free(LINKEDSEMI_TACH(dev)->timer);
}

static Property linkedsemi_tach_properties[] = {
    DEFINE_PROP_UINT32("clock-frequency", LinkedSemiTachState, clk_freq,
                       LINKEDSEMI_TACH_CLK_HZ),
    /* 0 = no fan attached: nothing is captured, the guest driver times out */
    DEFINE_PROP_UINT32("fan-rpm", LinkedSemiTachState, fan_rpm, 0),
    /* high pulse width as a percentage of one pulse, 50 = square wave */
    DEFINE_PROP_UINT32("fan-duty", LinkedSemiTachState, fan_duty,
                       LINKEDSEMI_TACH_FAN_DUTY_DEFAULT),
    DEFINE_PROP_END_OF_LIST(),
};

static void linkedsemi_tach_reset(DeviceState *dev)
{
    LinkedSemiTachState *s = LINKEDSEMI_TACH(dev);

    timer_del(s->timer);
    s->pre_div = 0;
    s->cnt_en = 0;
    memset(s->intr_msk, 0, sizeof(s->intr_msk));
    memset(s->intr_raw, 0, sizeof(s->intr_raw));
    memset(s->ctrl, 0, sizeof(s->ctrl));
    memset(s->high, 0, sizeof(s->high));
    memset(s->low, 0, sizeof(s->low));

    linkedsemi_tach_update_irq(s);
}

static void linkedsemi_tach_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX FAN_TACH controller";
    dc->realize = linkedsemi_tach_realize;
    dc->unrealize = linkedsemi_tach_unrealize;
    dc->reset = linkedsemi_tach_reset;
    device_class_set_props(dc, linkedsemi_tach_properties);
}

static const TypeInfo linkedsemi_tach_info = {
    .name          = TYPE_LINKEDSEMI_TACH,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedSemiTachState),
    .class_init    = linkedsemi_tach_class_init,
};

static void linkedsemi_tach_register_types(void)
{
    type_register_static(&linkedsemi_tach_info);
}

type_init(linkedsemi_tach_register_types)

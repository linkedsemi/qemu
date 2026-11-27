/*
 * Linkedsemi Real Time Clock (CMU910PIX) emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qapi/error.h"
#include "qemu/log.h"
#include "qemu/timer.h"
#include "hw/rtc/linkedsemi_rtc.h"
#include "hw/irq.h"
#include "sysemu/rtc.h"
#include "sysemu/sysemu.h"
#include "trace.h"

#define RTC_REG_IDX(offset)     ((offset) >> 2)

/*
 * Masks of the implemented bits of the writable registers.  Everything
 * else is reserved: ignored on write and read back as zero.
 */
#define LINKEDSEMI_RTC_CTRL_WMASK \
    (R_LINKEDSEMI_RTC_CTRL_RTC_EN_MASK | \
     R_LINKEDSEMI_RTC_CTRL_CALIB_EN_MASK | \
     R_LINKEDSEMI_RTC_CTRL_RTC_ALARM_EN_MASK | \
     R_LINKEDSEMI_RTC_CTRL_SET_TGGL_MASK | \
     R_LINKEDSEMI_RTC_CTRL_INTR_CLR_MASK)
#define LINKEDSEMI_RTC_CALIB_WMASK \
    (R_LINKEDSEMI_RTC_CALIB_CYC_1HZ_M1_MASK | \
     R_LINKEDSEMI_RTC_CALIB_CALIB_CYC_MASK)
#define LINKEDSEMI_RTC_TGT0_WMASK \
    (R_LINKEDSEMI_RTC_SET_TGT0_SEC_MASK | \
     R_LINKEDSEMI_RTC_SET_TGT0_MIN_MASK | \
     R_LINKEDSEMI_RTC_SET_TGT0_HOUR_MASK | \
     R_LINKEDSEMI_RTC_SET_TGT0_DAY_MASK)
#define LINKEDSEMI_RTC_TGT1_WMASK \
    (R_LINKEDSEMI_RTC_SET_TGT1_WEEK_MASK | \
     R_LINKEDSEMI_RTC_SET_TGT1_MON_MASK | \
     R_LINKEDSEMI_RTC_SET_TGT1_YEAR_MASK)

/* helpers */

static void linkedsemi_rtc_alarm(void *opaque);

static void linkedsemi_rtc_ctrl_en_sync(LinkedSemiRTCState *s, uint32_t val)
{
    s->rtc_enabled       = FIELD_EX32(val, LINKEDSEMI_RTC_CTRL, RTC_EN);
    s->rtc_alarm_enabled = FIELD_EX32(val, LINKEDSEMI_RTC_CTRL, RTC_ALARM_EN);
    s->calib_enabled     = FIELD_EX32(val, LINKEDSEMI_RTC_CTRL, CALIB_EN);
}

static void linkedsemi_rtc_update_irq(LinkedSemiRTCState *s)
{
    int intr = FIELD_EX32(s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_INTR)],
                          LINKEDSEMI_RTC_INTR, INTR);

    qemu_set_irq(s->irq, intr);
}

/*
 * Refresh the CUR registers from the current guest calendar.
 *
 * UM 3.30: seconds (0-59), minutes (0-59), hours (0-23), days (1-31, 0 is
 * meaningless), month (1-12), year (offset from 2000, i.e. 2026 -> 26).
 */
static void linkedsemi_rtc_update_time(LinkedSemiRTCState *s)
{
    struct tm tm;
    uint32_t cur0 = 0, cur1 = 0;

    qemu_get_timedate(&tm, s->diff);

    cur0 = FIELD_DP32(cur0, LINKEDSEMI_RTC_CUR0, SEC, tm.tm_sec);
    cur0 = FIELD_DP32(cur0, LINKEDSEMI_RTC_CUR0, MIN, tm.tm_min);
    cur0 = FIELD_DP32(cur0, LINKEDSEMI_RTC_CUR0, HOUR, tm.tm_hour);
    cur0 = FIELD_DP32(cur0, LINKEDSEMI_RTC_CUR0, DAY, MAX(tm.tm_mday, 1));

    cur1 = FIELD_DP32(cur1, LINKEDSEMI_RTC_CUR1, WEEK, tm.tm_wday);
    cur1 = FIELD_DP32(cur1, LINKEDSEMI_RTC_CUR1, MON, tm.tm_mon + 1);
    cur1 = FIELD_DP32(cur1, LINKEDSEMI_RTC_CUR1, YEAR,
                      MAX(tm.tm_year - 100, 0));

    s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CUR0)] = cur0;
    s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CUR1)] = cur1;

    trace_linkedsemi_rtc_guest_time(s->diff, tm.tm_year + 1900,
                                    tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                                    tm.tm_min, tm.tm_sec);
}

/*
 * Decode SET_TGT0/1 into a struct tm (same field encoding as CUR).
 *
 * The UM declares day 0 "meaningless" and month out of 1-12 invalid, so both
 * are WARL: a zero day is loaded as day 1 and a zero month as January, with a
 * guest error logged.
 */
static void linkedsemi_rtc_tgt_to_tm(LinkedSemiRTCState *s, struct tm *tm)
{
    uint32_t tgt0 = s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_SET_TGT0)];
    uint32_t tgt1 = s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_SET_TGT1)];

    memset(tm, 0, sizeof(*tm));
    tm->tm_sec  = FIELD_EX32(tgt0, LINKEDSEMI_RTC_SET_TGT0, SEC);
    tm->tm_min  = FIELD_EX32(tgt0, LINKEDSEMI_RTC_SET_TGT0, MIN);
    tm->tm_hour = FIELD_EX32(tgt0, LINKEDSEMI_RTC_SET_TGT0, HOUR);
    tm->tm_mday = FIELD_EX32(tgt0, LINKEDSEMI_RTC_SET_TGT0, DAY);
    tm->tm_mon  = FIELD_EX32(tgt1, LINKEDSEMI_RTC_SET_TGT1, MON);
    tm->tm_year = FIELD_EX32(tgt1, LINKEDSEMI_RTC_SET_TGT1, YEAR) + 100;

    if (tm->tm_mday == 0) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: day 0 is meaningless (UM 3.30), loading day 1\n",
                      __func__);
        tm->tm_mday = 1;
    }
    if (tm->tm_mon == 0) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: month 0 is out of range 1-12 (UM 3.30), "
                      "loading January\n", __func__);
        tm->tm_mon = 1;
    }
    tm->tm_mon -= 1;
}

/*
 * qemu_timedate_diff() returns "@tm - QEMU_CLOCK_HOST", while
 * qemu_get_timedate() reads rtc_clock.  Both share the same host
 * reference, so the difference of two qemu_timedate_diff() calls is the
 * offset from rtc_clock to @tm:
 *   diff = (tm - host) - (now - host) = tm - now
 */
static int64_t linkedsemi_rtc_offset_for(struct tm *tm)
{
    struct tm now;

    qemu_get_timedate(&now, 0);
    return (int64_t)qemu_timedate_diff(tm) -
           (int64_t)qemu_timedate_diff(&now);
}

/* Guest calendar = rtc_clock + diff. */
static void linkedsemi_rtc_guest_tm(LinkedSemiRTCState *s, struct tm *tm)
{
    qemu_get_timedate(tm, s->diff);
}

/* rtc_en 1->0: freeze.  Solidify the guest time as an offset from host. */
static void linkedsemi_rtc_freeze(LinkedSemiRTCState *s)
{
    struct tm tm;

    linkedsemi_rtc_guest_tm(s, &tm);
    s->frozen_diff = (int64_t)qemu_timedate_diff(&tm);
    trace_linkedsemi_rtc_freeze(s->frozen_diff, tm.tm_year + 1900,
                                tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                                tm.tm_min, tm.tm_sec);
    linkedsemi_rtc_update_time(s);
}

/* rtc_en 0->1: resume.  diff = frozen_diff - (now - host). */
static void linkedsemi_rtc_resume(LinkedSemiRTCState *s)
{
    struct tm now;

    qemu_get_timedate(&now, 0);
    s->diff = s->frozen_diff - (int64_t)qemu_timedate_diff(&now);
    trace_linkedsemi_rtc_resume(s->diff);
}

static void linkedsemi_rtc_update_alarm(LinkedSemiRTCState *s)
{
    struct tm tm, guest_now;
    int64_t delta, expire;

    timer_del(s->timer);
    if (!s->rtc_enabled || !s->rtc_alarm_enabled) {
        trace_linkedsemi_rtc_alarm_cancel();
        return;
    }

    linkedsemi_rtc_tgt_to_tm(s, &tm);
    linkedsemi_rtc_guest_tm(s, &guest_now);

    delta = (int64_t)qemu_timedate_diff(&tm) -
            (int64_t)qemu_timedate_diff(&guest_now);
    if (delta <= 0) {
        /* Target already reached: fire once, do not re-arm. */
        linkedsemi_rtc_alarm(s);
        return;
    }
    if (delta > 100LL * 365 * 24 * 3600) {
        /* Clamp so delta * NANOSECONDS_PER_SECOND cannot overflow. */
        delta = 100LL * 365 * 24 * 3600;
    }

    expire = qemu_clock_get_ns(rtc_clock) +
             delta * NANOSECONDS_PER_SECOND;
    timer_mod(s->timer, expire);
    trace_linkedsemi_rtc_alarm_schedule(delta * NANOSECONDS_PER_SECOND);
}

/* SET_TGGL 0->1: load SET_TGT0/1 into the running calendar. */
static void linkedsemi_rtc_load_time(LinkedSemiRTCState *s)
{
    struct tm tm = {0};

    linkedsemi_rtc_tgt_to_tm(s, &tm);

    /* New base: guest time is now the loaded calendar. */
    s->diff = linkedsemi_rtc_offset_for(&tm);
    s->frozen_diff = (int64_t)qemu_timedate_diff(&tm);

    trace_linkedsemi_rtc_load(s->diff, tm.tm_year + 1900, tm.tm_mon + 1,
                              tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);

    linkedsemi_rtc_update_time(s);
    linkedsemi_rtc_update_alarm(s);
}

/* Counter reached the target: raise INTR and the IRQ line. */
static void linkedsemi_rtc_alarm(void *opaque)
{
    LinkedSemiRTCState *s = opaque;

    if (!s->rtc_enabled || !s->rtc_alarm_enabled) {
        return;
    }

    s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_INTR)] |=
        R_LINKEDSEMI_RTC_INTR_INTR_MASK;
    trace_linkedsemi_rtc_alarm_raised();
    linkedsemi_rtc_update_irq(s);
}

static uint64_t linkedsemi_rtc_read(void *opaque, hwaddr offset,
                                    unsigned size)
{
    LinkedSemiRTCState *s = LINKEDSEMI_RTC(opaque);
    uint32_t val = 0;

    if (offset >= LINKEDSEMI_RTC_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds read at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return 0;
    }

    switch (offset) {
    case LINKEDSEMI_R_RTC_CTRL:
    case LINKEDSEMI_R_RTC_CALIB:
    case LINKEDSEMI_R_RTC_SET_TGT0:
    case LINKEDSEMI_R_RTC_SET_TGT1:
    case LINKEDSEMI_R_RTC_INTR:
        val = s->reg[RTC_REG_IDX(offset)];
        break;
    case LINKEDSEMI_R_RTC_CUR0:
    case LINKEDSEMI_R_RTC_CUR1:
        if (s->rtc_enabled) {
            linkedsemi_rtc_update_time(s);
        }
        val = s->reg[RTC_REG_IDX(offset)];
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: unsupported read at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        val = 0;
        break;
    }

    trace_linkedsemi_rtc_read(offset, val);
    return val;
}

static void linkedsemi_rtc_write(void *opaque, hwaddr offset,
                                 uint64_t value, unsigned size)
{
    LinkedSemiRTCState *s = LINKEDSEMI_RTC(opaque);

    if (offset >= LINKEDSEMI_RTC_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds write at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return;
    }

    trace_linkedsemi_rtc_write(offset, (uint32_t)value);

    switch (offset) {
    case LINKEDSEMI_R_RTC_CTRL: {
        uint32_t v = value & LINKEDSEMI_RTC_CTRL_WMASK;
        bool old_rtc_en = s->rtc_enabled;
        bool old_alarm_en = s->rtc_alarm_enabled;

        s->reg[RTC_REG_IDX(offset)] = v;
        linkedsemi_rtc_ctrl_en_sync(s, v);

        /* INTR_CLR: write 1 clears the interrupt */
        if (v & R_LINKEDSEMI_RTC_CTRL_INTR_CLR_MASK) {
            s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_INTR)] &=
                ~R_LINKEDSEMI_RTC_INTR_INTR_MASK;
            trace_linkedsemi_rtc_intr_clear();
            qemu_irq_lower(s->irq);
        }

        /* SET_TGGL is a write-1 trigger pulse and reads back as 0 */
        if (v & R_LINKEDSEMI_RTC_CTRL_SET_TGGL_MASK) {
            s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CTRL)] &=
                ~R_LINKEDSEMI_RTC_CTRL_SET_TGGL_MASK;
            linkedsemi_rtc_load_time(s);
        } else if (old_rtc_en && !s->rtc_enabled) {
            linkedsemi_rtc_freeze(s);
        } else if (!old_rtc_en && s->rtc_enabled) {
            linkedsemi_rtc_resume(s);
        }

        if (s->rtc_enabled != old_rtc_en ||
            s->rtc_alarm_enabled != old_alarm_en) {
            trace_linkedsemi_rtc_enable(s->rtc_enabled,
                                        s->rtc_alarm_enabled);
            linkedsemi_rtc_update_alarm(s);
        }
        break;
    }
    case LINKEDSEMI_R_RTC_CALIB:
        s->reg[RTC_REG_IDX(offset)] = value & LINKEDSEMI_RTC_CALIB_WMASK;
        break;
    case LINKEDSEMI_R_RTC_SET_TGT0:
        s->reg[RTC_REG_IDX(offset)] = value & LINKEDSEMI_RTC_TGT0_WMASK;
        linkedsemi_rtc_update_alarm(s);
        break;
    case LINKEDSEMI_R_RTC_SET_TGT1:
        s->reg[RTC_REG_IDX(offset)] = value & LINKEDSEMI_RTC_TGT1_WMASK;
        linkedsemi_rtc_update_alarm(s);
        break;

    /* CUR0, CUR1 and INTR are read-only */
    case LINKEDSEMI_R_RTC_CUR0:
    case LINKEDSEMI_R_RTC_CUR1:
    case LINKEDSEMI_R_RTC_INTR:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to read-only register at 0x%04"
                      HWADDR_PRIx "\n", __func__, offset);
        break;

    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: unsupported write at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        break;
    }
}

static const MemoryRegionOps linkedsemi_rtc_ops = {
    .read = linkedsemi_rtc_read,
    .write = linkedsemi_rtc_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

static void linkedsemi_rtc_reset(DeviceState *dev)
{
    LinkedSemiRTCState *s = LINKEDSEMI_RTC(dev);
    uint32_t v;

    memset(s->reg, 0, sizeof(s->reg));

    s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CTRL)] =
        FIELD_DP32(0, LINKEDSEMI_RTC_CTRL, INTR_CLR, 1);

    v = 0;
    v = FIELD_DP32(v, LINKEDSEMI_RTC_CUR0, SEC, 1);
    v = FIELD_DP32(v, LINKEDSEMI_RTC_CUR0, MIN, 1);
    v = FIELD_DP32(v, LINKEDSEMI_RTC_CUR0, HOUR, 1);
    v = FIELD_DP32(v, LINKEDSEMI_RTC_CUR0, DAY, 1);
    s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CUR0)] = v;

    v = 0;
    v = FIELD_DP32(v, LINKEDSEMI_RTC_CUR1, WEEK, 1);
    v = FIELD_DP32(v, LINKEDSEMI_RTC_CUR1, MON, 1);
    v = FIELD_DP32(v, LINKEDSEMI_RTC_CUR1, YEAR, 1);
    s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CUR1)] = v;

    qemu_set_irq(s->irq, 0);

    s->diff = 0;
    s->frozen_diff = 0;
    timer_del(s->timer);
    trace_linkedsemi_rtc_reg_reset();
    linkedsemi_rtc_ctrl_en_sync(s, s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CTRL)]);
}

static void linkedsemi_rtc_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedSemiRTCState *s = LINKEDSEMI_RTC(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_rtc_ops, s,
                          TYPE_LINKEDSEMI_RTC, LINKEDSEMI_RTC_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    s->timer = timer_new_ns(rtc_clock, linkedsemi_rtc_alarm, s);
    s->diff = 0;
    linkedsemi_rtc_ctrl_en_sync(s, s->reg[RTC_REG_IDX(LINKEDSEMI_R_RTC_CTRL)]);
}

DeviceState *linkedsemi_rtc_create(hwaddr addr, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_RTC);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

static void linkedsemi_rtc_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = linkedsemi_rtc_realize;
    dc->reset = linkedsemi_rtc_reset;
}

static const TypeInfo linkedsemi_rtc_info = {
    .name = TYPE_LINKEDSEMI_RTC,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedSemiRTCState),
    .class_init = linkedsemi_rtc_class_init,
};

static void linkedsemi_rtc_register_types(void)
{
    type_register_static(&linkedsemi_rtc_info);
}

type_init(linkedsemi_rtc_register_types)

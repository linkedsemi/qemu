/*
 * Linkedsemi CMU910PIX independent watchdog (IWDG / WDT) emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */


#include "qemu/osdep.h"
#include "qemu/log.h"
#include "qemu/timer.h"
#include "qapi/error.h"
#include "hw/watchdog/linkedsemi_wdt.h"
#include "hw/irq.h"
#include "sysemu/watchdog.h"

#include "trace.h"

#define WDT_REG_IDX(offset)     ((offset) >> 2)
#define WDT_REG(s, offset)      ((s)->reg[WDT_REG_IDX(offset)])

#define LINKEDSEMI_WDT_CTRL_WMASK \
    (R_LINKEDSEMI_WDT_CTRL_WDT_EN_MASK | \
     R_LINKEDSEMI_WDT_CTRL_WDT_RST_EN_MASK | \
     R_LINKEDSEMI_WDT_CTRL_WDT_INTR_CLR_MASK | \
     R_LINKEDSEMI_WDT_CTRL_WDT_CNT_CLR_MASK)

/*
 * Two-stage watchdog.  The phase (see LinkedSemiWDTPhase) is the only state
 * besides the registers; every transition below is one function.
 *
 *   event          from                          to
 *   ------------   ---------------------------   ---------------------------
 *   start          DISABLED                      RUNNING
 *   stop           any other phase               DISABLED
 *   feed           RUNNING / FIRST_TIMEOUT       RUNNING (counter reloaded)
 *   clear_intr     FIRST_TIMEOUT                 RUNNING (counter continues)
 *   first timeout  RUNNING                       FIRST_TIMEOUT (irq, reload)
 *   second timeout FIRST_TIMEOUT, wdt_rst_en=1   RESET_TRIGGERED (action)
 *   second timeout FIRST_TIMEOUT, wdt_rst_en=0   FIRST_TIMEOUT (reload)
 *
 * RESET_TRIGGERED is left only by a system reset or by clearing wdt_en.
 * The latter matters for -watchdog-action none/pause/debug, where the guest
 * keeps running after the action was requested.
 */

/* ==== helper function ==== */
/*
 * wdt_load resets to 0 (UM 3.29) and the counter reloads from it on every
 * underflow, so a zero load is simply the shortest period: one tick.  This
 * also keeps the QEMUTimer from ever being armed with a zero delay.
 */
static uint32_t linkedsemi_wdt_period_ticks(LinkedSemiWDTState *s)
{
    return MAX(WDT_REG(s, LINKEDSEMI_R_WDT_LOAD), LINKEDSEMI_WDT_MIN_LOAD);
}

/* Remaining counter value as the guest would read it. */
static uint32_t linkedsemi_wdt_current_count(LinkedSemiWDTState *s)
{
    int64_t remain_ns;

    if (!timer_pending(s->timer)) {
        /* frozen: reset value, value at wdt_en=0, or 0 after the action */
        return WDT_REG(s, LINKEDSEMI_R_WDT_CNT);
    }

    remain_ns = timer_expire_time_ns(s->timer) -
                qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    if (remain_ns <= 0) {
        return 0;
    }
    return muldiv64(remain_ns, s->clk_freq, NANOSECONDS_PER_SECOND);
}

static void linkedsemi_wdt_update_irq(LinkedSemiWDTState *s)
{
    qemu_set_irq(s->irq, FIELD_EX32(WDT_REG(s, LINKEDSEMI_R_WDT_INTR),
                                    LINKEDSEMI_WDT_INTR, WDT_INTR));
}

/* (Re)load the counter from wdt_load: one full period from now. */
static void linkedsemi_wdt_reload(LinkedSemiWDTState *s)
{
    int64_t period_ns = muldiv64(linkedsemi_wdt_period_ticks(s),
                                 NANOSECONDS_PER_SECOND, s->clk_freq);

    timer_mod(s->timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + period_ns);
}

/* ==== state machine events ==== */
/* START: wdt_en 0 -> 1 */
static void linkedsemi_wdt_start(LinkedSemiWDTState *s)
{
    s->phase = LINKEDSEMI_WDT_RUNNING;
    linkedsemi_wdt_reload(s);
}

/* STOP: wdt_en 1 -> 0.  The visible counter keeps what was left. */
static void linkedsemi_wdt_stop(LinkedSemiWDTState *s)
{
    WDT_REG(s, LINKEDSEMI_R_WDT_CNT) = linkedsemi_wdt_current_count(s);
    timer_del(s->timer);
    s->phase = LINKEDSEMI_WDT_DISABLED;
}

/* FEED: wdt_cnt_clr written with 1 (W1T). */
static void linkedsemi_wdt_feed(LinkedSemiWDTState *s)
{
    switch (s->phase) {
    case LINKEDSEMI_WDT_DISABLED:
        WDT_REG(s, LINKEDSEMI_R_WDT_CNT) = WDT_REG(s, LINKEDSEMI_R_WDT_LOAD);
        break;
    case LINKEDSEMI_WDT_RUNNING:
    case LINKEDSEMI_WDT_FIRST_TIMEOUT:
        s->phase = LINKEDSEMI_WDT_RUNNING;
        linkedsemi_wdt_reload(s);
        break;
    case LINKEDSEMI_WDT_RESET_TRIGGERED:
        break;      /* the action was already requested */
    }
}

/* CLR_INTR: wdt_intr_clr written with 1; the counter keeps running. */
static void linkedsemi_wdt_clear_intr(LinkedSemiWDTState *s)
{
    WDT_REG(s, LINKEDSEMI_R_WDT_INTR) = 0;
    linkedsemi_wdt_update_irq(s);

    if (s->phase == LINKEDSEMI_WDT_FIRST_TIMEOUT) {
        s->phase = LINKEDSEMI_WDT_RUNNING;
    }
}

/* TO_1ST: raise the interrupt (unless masked by wdt_intr_clr), keep going. */
static void linkedsemi_wdt_first_timeout(LinkedSemiWDTState *s)
{
    s->phase = LINKEDSEMI_WDT_FIRST_TIMEOUT;
    linkedsemi_wdt_reload(s);

    if (!FIELD_EX32(WDT_REG(s, LINKEDSEMI_R_WDT_CTRL),
                    LINKEDSEMI_WDT_CTRL, WDT_INTR_CLR)) {
        WDT_REG(s, LINKEDSEMI_R_WDT_INTR) =
            FIELD_DP32(0, LINKEDSEMI_WDT_INTR, WDT_INTR, 1);
        linkedsemi_wdt_update_irq(s);
    }
}

/*
 * TO_2ND_RST / TO_2ND_IGN: nobody fed the dog or cleared the interrupt in
 * time.  With wdt_rst_en request the watchdog action and stop; otherwise
 * just keep counting.  This must not look at wdt_intr_clr, which is the
 * level interrupt mask/clear bit and not a precondition for the reset.
 */
static void linkedsemi_wdt_second_timeout(LinkedSemiWDTState *s)
{
    if (!FIELD_EX32(WDT_REG(s, LINKEDSEMI_R_WDT_CTRL),
                    LINKEDSEMI_WDT_CTRL, WDT_RST_EN)) {
        linkedsemi_wdt_reload(s);
        return;
    }

    s->phase = LINKEDSEMI_WDT_RESET_TRIGGERED;
    WDT_REG(s, LINKEDSEMI_R_WDT_CNT) = 0;   /* counter stopped at 0 */
    qemu_log_mask(CPU_LOG_RESET,
                  "linkedsemi_wdt: second timeout without a feed, "
                  "performing watchdog action\n");
    watchdog_perform_action();
}

/* Timer callback: the counter reached 0. */
static void linkedsemi_wdt_timeout(void *opaque)
{
    LinkedSemiWDTState *s = LINKEDSEMI_WDT(opaque);

    if (s->phase == LINKEDSEMI_WDT_FIRST_TIMEOUT) {
        linkedsemi_wdt_second_timeout(s);
    } else {
        linkedsemi_wdt_first_timeout(s);
    }
}

/*
 * Create one watchdog instance and map it at @addr, wiring its single
 * interrupt output to @irq.  Mirrors linkedsemi_rtc_create().
 */
DeviceState *linkedsemi_wdt_create(hwaddr addr, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_WDT);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

/* ==== MMIO ==== */
static uint64_t linkedsemi_wdt_read(void *opaque, hwaddr offset, unsigned size)
{
    LinkedSemiWDTState *s = LINKEDSEMI_WDT(opaque);
    uint32_t val = 0;

    if (offset >= LINKEDSEMI_WDT_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds read at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return 0;
    }

    switch (offset) {
    case LINKEDSEMI_R_WDT_LOAD:
    case LINKEDSEMI_R_WDT_CTRL:
    case LINKEDSEMI_R_WDT_INTR:
        val = WDT_REG(s, offset);
        break;
    case LINKEDSEMI_R_WDT_CNT:
        val = linkedsemi_wdt_current_count(s);
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: unsupported read at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        break;
    }

    trace_linkedsemi_wdt_read(offset, val);
    return val;
}

/*
 * wdt_load only takes effect at the next reload (start, feed or underflow);
 * a running counter is left alone.
 */
static void linkedsemi_wdt_write_load(LinkedSemiWDTState *s, uint32_t value)
{
    WDT_REG(s, LINKEDSEMI_R_WDT_LOAD) = value;
}

static void linkedsemi_wdt_write_ctrl(LinkedSemiWDTState *s, uint32_t value)
{
    bool was_enabled = FIELD_EX32(WDT_REG(s, LINKEDSEMI_R_WDT_CTRL),
                                  LINKEDSEMI_WDT_CTRL, WDT_EN);
    bool enable;

    value &= LINKEDSEMI_WDT_CTRL_WMASK;
    enable = FIELD_EX32(value, LINKEDSEMI_WDT_CTRL, WDT_EN);

    /* wdt_cnt_clr is a write-1 trigger and always reads back as 0. */
    WDT_REG(s, LINKEDSEMI_R_WDT_CTRL) =
        FIELD_DP32(value, LINKEDSEMI_WDT_CTRL, WDT_CNT_CLR, 0);

    if (!was_enabled && enable) {
        linkedsemi_wdt_start(s);
    } else if (was_enabled && !enable) {
        linkedsemi_wdt_stop(s);
    }

    if (FIELD_EX32(value, LINKEDSEMI_WDT_CTRL, WDT_INTR_CLR)) {
        linkedsemi_wdt_clear_intr(s);
    }
    if (FIELD_EX32(value, LINKEDSEMI_WDT_CTRL, WDT_CNT_CLR)) {
        linkedsemi_wdt_feed(s);
    }
    /* wdt_rst_en is only sampled when the second underflow happens. */
}

static void linkedsemi_wdt_write(void *opaque, hwaddr offset,
                                 uint64_t value, unsigned size)
{
    LinkedSemiWDTState *s = LINKEDSEMI_WDT(opaque);

    if (offset >= LINKEDSEMI_WDT_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds write at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return;
    }

    trace_linkedsemi_wdt_write(offset, (uint32_t)value);

    switch (offset) {
    case LINKEDSEMI_R_WDT_LOAD:
        linkedsemi_wdt_write_load(s, value);
        break;
    case LINKEDSEMI_R_WDT_CTRL:
        linkedsemi_wdt_write_ctrl(s, value);
        break;
    case LINKEDSEMI_R_WDT_CNT:
    case LINKEDSEMI_R_WDT_INTR:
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

static const MemoryRegionOps linkedsemi_wdt_ops = {
    .read = linkedsemi_wdt_read,
    .write = linkedsemi_wdt_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/* ==== QOM ==== */
static void linkedsemi_wdt_reset(DeviceState *dev)
{
    LinkedSemiWDTState *s = LINKEDSEMI_WDT(dev);

    WDT_REG(s, LINKEDSEMI_R_WDT_LOAD) = 0;     /* UM: reset value 0 */
    WDT_REG(s, LINKEDSEMI_R_WDT_CTRL) =
        FIELD_DP32(0, LINKEDSEMI_WDT_CTRL, WDT_INTR_CLR, 1);
    /* UM: wdt_cnt reads 0xffffffff until the counter has been started. */
    WDT_REG(s, LINKEDSEMI_R_WDT_CNT) = 0xffffffff;
    WDT_REG(s, LINKEDSEMI_R_WDT_INTR) = 0;

    timer_del(s->timer);
    s->phase = LINKEDSEMI_WDT_DISABLED;
    linkedsemi_wdt_update_irq(s);
}

static void linkedsemi_wdt_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedSemiWDTState *s = LINKEDSEMI_WDT(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_wdt_ops, s,
                          TYPE_LINKEDSEMI_WDT, LINKEDSEMI_WDT_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, linkedsemi_wdt_timeout, s);
    s->clk_freq = LINKEDSEMI_WDT_CLK_HZ;
}

static void linkedsemi_wdt_unrealize(DeviceState *dev)
{
    LinkedSemiWDTState *s = LINKEDSEMI_WDT(dev);

    timer_free(s->timer);
}

static void linkedsemi_wdt_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX watchdog";
    dc->realize = linkedsemi_wdt_realize;
    dc->unrealize = linkedsemi_wdt_unrealize;
    dc->reset = linkedsemi_wdt_reset;
}

static const TypeInfo linkedsemi_wdt_info = {
    .name          = TYPE_LINKEDSEMI_WDT,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedSemiWDTState),
    .class_init    = linkedsemi_wdt_class_init,
};

static void linkedsemi_wdt_register_types(void)
{
    type_register_static(&linkedsemi_wdt_info);
}

type_init(linkedsemi_wdt_register_types)

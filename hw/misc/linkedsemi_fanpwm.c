/*
 * Linkedsemi CMU910PIX FAN PWM emulation.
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
#include "hw/misc/linkedsemi_fanpwm.h"
#include "hw/irq.h"

#include "trace.h"

/*
 * What is modelled
 * ----------------
 * The PWM outputs have no pin in QEMU, so no device observes the waveform.
 * Visible to software, and therefore modelled:
 *   - the whole register file of UM 3.32.2 (70 registers plus the holes),
 *   - the per channel start interrupt, every pwmN_num PWM cycles,
 *   - the per channel end interrupt, when a running channel stops outputting,
 *   - the mask/status/clear/raw path and the level sensitive IRQ line.
 *
 * Deliberately not modelled:
 *   - the waveform itself, hence pol/cmp/high only act as storage,
 *   - the DMA request selected by pwmN_ctrl.dma_en and divided by pwmN_num
 *     (no SoC side handshake is documented),
 *   - pwm_pre_div / cyc / num only feed the timer, high is pure storage.
 */


/* ==== helper function ==== */
/*
 * the time in ns of pwm_num pwm_cyc
 * ticks = num * cyc * (pre_div + 1) [*2]
 * period = ticks * ns_per_tick
 */
static int64_t linkedsemi_pwm_period_ns(LinkedSemiPWMState *s, int ch_idx)
{
    LinkedSemiPWMChannel *ch = &s->ch[ch_idx];

    uint64_t ticks = 0;

    if (!ch->cyc || !s->clk_freq) {
        return 0;
    }

    ticks = (uint64_t)ch->cyc * (s->pre_div + 1);
    if (FIELD_EX32(ch->ctrl, LINKEDSEMI_PWM0_PWM_CTRL, MODE)) {
        ticks *= 2;    /* mode = 1 */
    }
    ticks *= MAX(ch->num, 1);

    return MAX(muldiv64(ticks, NANOSECONDS_PER_SECOND, s->clk_freq), 1);
}

/*
 * 0x008 and 0x00c: UM 3.32.2 defines no register in these slots, they read as
 * 0 and writes are dropped.  That is a legal access of an unimplemented
 * location, so it is traced with LOG_UNIMP instead of LOG_GUEST_ERROR.
 */
static bool linkedsemi_pwm_is_hole(hwaddr offset)
{
    return offset == LINKEDSEMI_R_PWM_HOLE0 || offset == LINKEDSEMI_R_PWM_HOLE1;
}

static void linkedsemi_pwm_update_irq(LinkedSemiPWMState *s)
{
    uint32_t stt = s->intr_raw & s->intr_msk;

    qemu_set_irq(s->irq, stt != 0);
}

static void linkedsemi_pwm_raise(LinkedSemiPWMState *s, uint32_t bits)
{
    s->intr_raw |= bits;
    linkedsemi_pwm_update_irq(s);
}

/*
 * Re-arm or stop one channel after its programming changed.  The timer keeps
 * running untouched while the period is unchanged, so that writing an
 * unrelated field does not shift the interrupt phase.
 */
static void linkedsemi_pwm_refresh(LinkedSemiPWMState *s, unsigned ch_idx)
{
    LinkedSemiPWMChannel *ch = &s->ch[ch_idx];
    int64_t period_ns = linkedsemi_pwm_period_ns(s, ch_idx);
    bool running = extract32(s->en, ch_idx, 1) && (period_ns > 0);

    if (running && (!ch->running || period_ns != ch->period_ns)) {
        /* enable, or the period really changed: (re)arm from now */
        ch->period_ns = period_ns;
        timer_mod(ch->timer,
                  qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + period_ns);
    } else if (!running && ch->running) {
        /* stop: "triggered when PWMN stops to output" */
        timer_del(ch->timer);
        ch->period_ns = 0;
        linkedsemi_pwm_raise(s, LINKEDSEMI_PWM_INTR_STT_INTR_END(ch_idx));
    }

    ch->running = running;
}

/* Timer callback: one more pwmN_num PWM cycles have elapsed. */
static void linkedsemi_pwm_timer_cb(void *opaque)
{
    LinkedSemiPWMChannel *ch = opaque;
    LinkedSemiPWMState *s = ch->parent;

    if (!ch->running) {
        return;
    }

    linkedsemi_pwm_raise(s, LINKEDSEMI_PWM_INTR_STT_INTR_START(ch->index));
    if (ch->period_ns > 0) {
        timer_mod(ch->timer,
                  qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + ch->period_ns);
    }
}


/*
 * Create one FAN_PWM instance, map its 4 KiB register window at @addr and
 * wire the single interrupt line to @irq.
 */
DeviceState *linkedsemi_pwm_create(hwaddr addr, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_PWM);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

/* ==== MMIO ==== */
static uint64_t linkedsemi_pwm_read(void *opaque, hwaddr offset, unsigned size)
{
    LinkedSemiPWMState *s = LINKEDSEMI_PWM(opaque);

    if (offset >= LINKEDSEMI_PWM_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds read at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return 0;
    }

    if (linkedsemi_pwm_is_hole(offset)) {
        qemu_log_mask(LOG_UNIMP,
                      "%s: read from hole at 0x%03" HWADDR_PRIx "\n",
                      __func__, offset);
        return 0;
    }

     /* 1. global registers */
    switch (offset) {
    case LINKEDSEMI_R_PWM_EN:
        return s->en;
    case LINKEDSEMI_R_PWM_PRE_DIV:
        return s->pre_div;
    case LINKEDSEMI_R_PWM_INTR_MSK:
        return s->intr_msk;
    case LINKEDSEMI_R_PWM_INTR_CLR:
        return 0;     /* write only, read always 0 */
    case LINKEDSEMI_R_PWM_INTR_STT:
        return s->intr_raw & s->intr_msk;
    case LINKEDSEMI_R_PWM_INTR_RAW:
        return s->intr_raw;
    }

    /* 2. control registers: CTRL (0x020 ~ 0x05c) */
    if (offset >= LINKEDSEMI_R_PWM_CTRL(0) &&
        offset <= A_LINKEDSEMI_PWM_PWM15_CTRL) {
        unsigned ch_idx = (offset - LINKEDSEMI_R_PWM_CTRL(0)) / 4;

        return s->ch[ch_idx].ctrl;
    }

    /* 3. param registers: CYC / HIGH / NUM (0x060 ~ 0x15c) */
    if (offset >= LINKEDSEMI_R_PWM_CYC(0) &&
        offset < LINKEDSEMI_R_PWM_CYC(LINKEDSEMI_PWM_NR_CHANNELS)) {
        unsigned ch_idx =
            (offset - LINKEDSEMI_R_PWM_CYC(0)) / LINKEDSEMI_PWM_PARAM_STRIDE;
        unsigned param_offset =
            (offset - LINKEDSEMI_R_PWM_CYC(0)) % LINKEDSEMI_PWM_PARAM_STRIDE;

        switch (param_offset) {
        case LINKEDSEMI_PWM_PARAM_CYC:
            return s->ch[ch_idx].cyc;
        case LINKEDSEMI_PWM_PARAM_HIGH:
            return s->ch[ch_idx].high;
        case LINKEDSEMI_PWM_PARAM_NUM:
            return s->ch[ch_idx].num;
        case LINKEDSEMI_PWM_PARAM_HOLE:
            /* UM 3.32.2 has no register in this slot: a legal hole */
            qemu_log_mask(LOG_UNIMP,
                          "%s: read from hole at 0x%03" HWADDR_PRIx "\n",
                          __func__, offset);
            return 0;
        default:
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: Bad channel offset 0x%04" HWADDR_PRIx "\n",
                          __func__, offset);
            return 0;
        }
    }

    qemu_log_mask(LOG_GUEST_ERROR,
                  "%s: Bad offset 0x%04" HWADDR_PRIx "\n", __func__, offset);
    return 0;
}

static void linkedsemi_pwm_write_en(LinkedSemiPWMState *s, uint32_t value)
{
    uint32_t en = FIELD_EX32(value, LINKEDSEMI_PWM_EN, CH_EN);
    /* write only strobe, reads back as 0 */
    uint32_t dis = FIELD_EX32(value, LINKEDSEMI_PWM_EN, CH_DIS);
    int ch_idx;

    /*
     * Writing 1 to en sets that channel's enable bit without touching the
     * other channels; writing 1 to dis clears it and wins when both appear in
     * the same write.  This is not "s->en = en & ~dis": the en bits are
     * write-1-to-set, not absolute.
     */
    s->en = (s->en | en) & ~dis;

    for (ch_idx = 0; ch_idx < LINKEDSEMI_PWM_NR_CHANNELS; ch_idx++) {
        linkedsemi_pwm_refresh(s, ch_idx);
    }
}

static void linkedsemi_pwm_write_pre_div(LinkedSemiPWMState *s,
                                         uint32_t value)
{
    int ch_idx;

    s->pre_div = extract32(value, 0, 8);

    /* The prescaler is shared, so every running channel changes period. */
    for (ch_idx = 0; ch_idx < LINKEDSEMI_PWM_NR_CHANNELS; ch_idx++) {
        linkedsemi_pwm_refresh(s, ch_idx);
    }
}

static void linkedsemi_pwm_write_ctrl(LinkedSemiPWMState *s, unsigned ch_idx,
                                      uint32_t value)
{
    s->ch[ch_idx].ctrl = value & LINKEDSEMI_PWM_CTRL_WMASK;
    linkedsemi_pwm_refresh(s, ch_idx);
}

static void linkedsemi_pwm_write_cyc(LinkedSemiPWMState *s, unsigned ch_idx,
                                     uint32_t value)
{
    s->ch[ch_idx].cyc = extract16(value, 0, 16);
    linkedsemi_pwm_refresh(s, ch_idx);
}

static void linkedsemi_pwm_write_high(LinkedSemiPWMState *s, unsigned ch_idx,
                                      uint32_t value)
{
    /* Only the output shape; nothing observable changes. */
    s->ch[ch_idx].high = extract16(value, 0, 16);
}

static void linkedsemi_pwm_write_num(LinkedSemiPWMState *s, unsigned ch_idx,
                                     uint32_t value)
{
    s->ch[ch_idx].num = extract8(value, 0, 8);
    linkedsemi_pwm_refresh(s, ch_idx);
}

static void linkedsemi_pwm_write(void *opaque, hwaddr offset,
                                 uint64_t value, unsigned size)
{
    LinkedSemiPWMState *s = LINKEDSEMI_PWM(opaque);

    if (offset >= LINKEDSEMI_PWM_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds write at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return;
    }

    if (linkedsemi_pwm_is_hole(offset)) {
        qemu_log_mask(LOG_UNIMP,
                      "%s: write to hole at 0x%03" HWADDR_PRIx " ignored\n",
                      __func__, offset);
        return;
    }

    /* 1. global registers */
    switch (offset) {
    case LINKEDSEMI_R_PWM_EN:
        linkedsemi_pwm_write_en(s, value);
        return;
    case LINKEDSEMI_R_PWM_PRE_DIV:
        linkedsemi_pwm_write_pre_div(s, value);
        return;
    case LINKEDSEMI_R_PWM_INTR_MSK:
        s->intr_msk = extract32(value, 0, 32);
        linkedsemi_pwm_update_irq(s);
        return;
    case LINKEDSEMI_R_PWM_INTR_CLR:
        s->intr_raw &= ~extract32(value, 0, 32);
        linkedsemi_pwm_update_irq(s);
        return;
    case LINKEDSEMI_R_PWM_INTR_STT:
    case LINKEDSEMI_R_PWM_INTR_RAW:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to read-only register at 0x%04"
                      HWADDR_PRIx "\n", __func__, offset);
        return;
    }

    /* 2. control registers: CTRL (0x020 ~ 0x05c) */
    if (offset >= LINKEDSEMI_R_PWM_CTRL(0) &&
        offset <= A_LINKEDSEMI_PWM_PWM15_CTRL) {
        linkedsemi_pwm_write_ctrl(s,
                                  (offset - LINKEDSEMI_R_PWM_CTRL(0)) / 4,
                                  value);
        return;
    }

    /* 3. param registers: CYC / HIGH / NUM (0x060 ~ 0x15c) */
    if (offset >= LINKEDSEMI_R_PWM_CYC(0) &&
        offset < LINKEDSEMI_R_PWM_CYC(LINKEDSEMI_PWM_NR_CHANNELS)) {
        unsigned ch_idx =
            (offset - LINKEDSEMI_R_PWM_CYC(0)) / LINKEDSEMI_PWM_PARAM_STRIDE;
        unsigned param_offset =
            (offset - LINKEDSEMI_R_PWM_CYC(0)) % LINKEDSEMI_PWM_PARAM_STRIDE;

        switch (param_offset) {
        case LINKEDSEMI_PWM_PARAM_CYC:
            linkedsemi_pwm_write_cyc(s, ch_idx, value);
            return;
        case LINKEDSEMI_PWM_PARAM_HIGH:
            linkedsemi_pwm_write_high(s, ch_idx, value);
            return;
        case LINKEDSEMI_PWM_PARAM_NUM:
            linkedsemi_pwm_write_num(s, ch_idx, value);
            return;
        case LINKEDSEMI_PWM_PARAM_HOLE:
            /* UM 3.32.2 has no register in this slot: a legal hole */
            qemu_log_mask(LOG_UNIMP,
                          "%s: write to hole at 0x%03" HWADDR_PRIx
                          " ignored\n", __func__, offset);
            return;
        default:
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: Bad channel parameter offset 0x%04"
                          HWADDR_PRIx "\n", __func__, offset);
            return;
        }
    }

    qemu_log_mask(LOG_GUEST_ERROR,
                  "%s: Bad offset 0x%04" HWADDR_PRIx "\n", __func__, offset);
}

/* MMIO entry points: trace every access, then dispatch to the register file. */
static uint64_t linkedsemi_pwm_mmio_read(void *opaque, hwaddr offset,
                                         unsigned size)
{
    uint32_t value = linkedsemi_pwm_read(opaque, offset, size);

    trace_linkedsemi_pwm_read(offset, value);
    return value;
}

static void linkedsemi_pwm_mmio_write(void *opaque, hwaddr offset,
                                      uint64_t value, unsigned size)
{
    trace_linkedsemi_pwm_write(offset, (uint32_t)value);
    linkedsemi_pwm_write(opaque, offset, value, size);
}

static const MemoryRegionOps linkedsemi_pwm_ops = {
    .read = linkedsemi_pwm_mmio_read,
    .write = linkedsemi_pwm_mmio_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/* ==== QOM ==== */
static void linkedsemi_pwm_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedSemiPWMState *s = LINKEDSEMI_PWM(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_pwm_ops, s,
                          TYPE_LINKEDSEMI_PWM, LINKEDSEMI_PWM_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    for (int ch_idx = 0; ch_idx < LINKEDSEMI_PWM_NR_CHANNELS; ch_idx++) {
        LinkedSemiPWMChannel *ch = &s->ch[ch_idx];

        ch->parent = s;
        ch->index = ch_idx;
        ch->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL,
                                 linkedsemi_pwm_timer_cb, ch);
    }

    s->clk_freq = LINKEDSEMI_PWM_CLK_HZ;
}

static void linkedsemi_pwm_reset(DeviceState *dev)
{
    LinkedSemiPWMState *s = LINKEDSEMI_PWM(dev);

    s->en = 0;
    s->pre_div = 0;
    s->intr_msk = 0;
    s->intr_raw = 0;

    for (int ch_idx = 0; ch_idx < LINKEDSEMI_PWM_NR_CHANNELS; ch_idx++) {
        LinkedSemiPWMChannel *ch = &s->ch[ch_idx];

        ch->ctrl = 0;
        ch->cyc = 0;
        ch->high = 0;
        ch->num = 0;
        ch->period_ns = 0;
        ch->running = false;
        timer_del(ch->timer);
    }

    linkedsemi_pwm_update_irq(s);
}

static void linkedsemi_pwm_unrealize(DeviceState *dev)
{
    LinkedSemiPWMState *s = LINKEDSEMI_PWM(dev);

    for (int ch_idx = 0; ch_idx < LINKEDSEMI_PWM_NR_CHANNELS; ch_idx++) {
        timer_free(s->ch[ch_idx].timer);
    }
}

static void linkedsemi_pwm_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX FAN_PWM controller";
    dc->realize = linkedsemi_pwm_realize;
    dc->unrealize = linkedsemi_pwm_unrealize;
    dc->reset = linkedsemi_pwm_reset;
}

static const TypeInfo linkedsemi_pwm_info = {
    .name          = TYPE_LINKEDSEMI_PWM,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedSemiPWMState),
    .class_init    = linkedsemi_pwm_class_init,
};


static void linkedsemi_pwm_register_types(void)
{
    type_register_static(&linkedsemi_pwm_info);
}

type_init(linkedsemi_pwm_register_types)

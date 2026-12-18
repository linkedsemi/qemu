/*
 * Linkedsemi CMU910PIX JTAG Master emulation.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One instance per JTAG master controller (jtagm0/jtagm1).
 *
 * What is modelled
 * ----------------
 *  - the SYSCTRL1..13 register file (UM V0.6 section 3.23.2);
 *  - the TMS, TDI, DW and TDO FIFOs (16 entries each, as used by the vendor
 *    Linux and Zephyr drivers);
 *  - frame execution: on a write of 0 to FIFO_WREN, each queued
 *    (TMS, TDI, DW) triplet clocks the peer TAP for DW TCK cycles and the
 *    sampled TDO bits are packed LSB first into one TDO FIFO word;
 *  - the raw/mask/status interrupt path and the level-sensitive PLIC line;
 *  - TCK divider and capture delay registers as storage.
 *
 * Not modelled
 * ------------
 *  - TCK timing: frames complete immediately in the MMIO write, so the
 *    divider/delay fields do not affect latency;
 *  - pin multiplexing (GPIO/pinctrl); the machine links a peer TAP directly;
 *  - TRST gating: TRST low resets the peer TAP on assertion, but the model
 *    does not hold TCK stopped while TRST stays low (four-wire boards and
 *    the Zephyr driver never program TRST).
 */

#include "qemu/osdep.h"
#include "qemu/bitops.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qapi/error.h"
#include "hw/irq.h"
#include "hw/misc/jtag_tap.h"
#include "hw/misc/linkedsemi_jtagm.h"
#include "hw/qdev-properties.h"
#include "migration/vmstate.h"
#include "trace.h"

/* ==== FIFO helpers ==== */

static bool jtagm_fifo_empty(const JtagmFifo *f)
{
    return f->count == 0;
}

static bool jtagm_fifo_full(const JtagmFifo *f)
{
    return f->count >= LINKEDSEMI_JTAGM_FIFO_DEPTH;
}

static void jtagm_fifo_reset(JtagmFifo *f)
{
    memset(f, 0, sizeof(*f));
}

static bool jtagm_fifo_push(JtagmFifo *f, uint32_t value)
{
    if (jtagm_fifo_full(f)) {
        return false;
    }
    f->data[f->tail] = value;
    f->tail = (f->tail + 1) % LINKEDSEMI_JTAGM_FIFO_DEPTH;
    f->count++;
    return true;
}

static bool jtagm_fifo_pop(JtagmFifo *f, uint32_t *value)
{
    if (jtagm_fifo_empty(f)) {
        return false;
    }
    *value = f->data[f->head];
    f->head = (f->head + 1) % LINKEDSEMI_JTAGM_FIFO_DEPTH;
    f->count--;
    return true;
}

/* ==== Interrupt / status ==== */

static bool jtagm_tx_full(LinkedSemiJtagmState *s)
{
    return jtagm_fifo_full(&s->tms_fifo) ||
           jtagm_fifo_full(&s->tdi_fifo) ||
           jtagm_fifo_full(&s->dw_fifo);
}

static bool jtagm_tx_empty(LinkedSemiJtagmState *s)
{
    return jtagm_fifo_empty(&s->tms_fifo) &&
           jtagm_fifo_empty(&s->tdi_fifo) &&
           jtagm_fifo_empty(&s->dw_fifo);
}

static uint32_t jtagm_intr_raw(LinkedSemiJtagmState *s)
{
    uint32_t raw = 0;

    if (jtagm_tx_full(s)) {
        raw |= LINKEDSEMI_JTAGM_INTR_TX_FIFO_FULL;
    }
    if (jtagm_tx_empty(s)) {
        raw |= LINKEDSEMI_JTAGM_INTR_TX_FIFO_EMPTY;
    }
    if (jtagm_fifo_full(&s->tdo_fifo)) {
        raw |= LINKEDSEMI_JTAGM_INTR_RX_FIFO_FULL;
    }
    if (jtagm_fifo_empty(&s->tdo_fifo)) {
        raw |= LINKEDSEMI_JTAGM_INTR_RX_FIFO_EMPTY;
    }
    if (s->tdo_fifo.count > (s->tdo_ft & LINKEDSEMI_JTAGM_TDO_FT_MASK)) {
        raw |= LINKEDSEMI_JTAGM_INTR_RX_FIFO_ALMOST_FULL;
    }
    return raw;
}

static void jtagm_update_irq(LinkedSemiJtagmState *s)
{
    uint32_t stt = jtagm_intr_raw(s) & s->intr_msk;

    qemu_set_irq(s->irq, stt != 0);
}

/* ==== Transfer engine ==== */

static uint8_t jtagm_target_clock(LinkedSemiJtagmState *s, bool tms, bool tdi)
{
    JtagTargetClass *jtc;

    if (!s->target) {
        return 0;
    }
    jtc = JTAG_TARGET_GET_CLASS(s->target);
    if (!jtc->clock) {
        return 0;
    }
    return jtc->clock(s->target, tms, tdi) & 1;
}

static void jtagm_target_set_trst(LinkedSemiJtagmState *s, bool asserted)
{
    JtagTargetClass *jtc;

    if (!s->target) {
        return;
    }
    jtc = JTAG_TARGET_GET_CLASS(s->target);
    if (jtc->set_trst) {
        jtc->set_trst(s->target, asserted);
    }
}

/*
 * Consume queued (TMS, TDI, DW) frames while the TDO FIFO has room.  If TDO
 * is full the remaining frames stay in the TX FIFOs and are resumed when
 * software drains TDO, modelling the hardware's FIFO backpressure.
 */
static void jtagm_run(LinkedSemiJtagmState *s)
{
    while (!jtagm_fifo_empty(&s->tms_fifo) &&
           !jtagm_fifo_empty(&s->tdi_fifo) &&
           !jtagm_fifo_empty(&s->dw_fifo) &&
           !jtagm_fifo_full(&s->tdo_fifo)) {
        uint32_t tms, tdi, dw, tdo_word = 0;
        unsigned i;

        jtagm_fifo_pop(&s->tms_fifo, &tms);
        jtagm_fifo_pop(&s->tdi_fifo, &tdi);
        jtagm_fifo_pop(&s->dw_fifo, &dw);
        dw &= LINKEDSEMI_JTAGM_DW_MASK;

        for (i = 0; i < dw; i++) {
            bool tms_bit = i < 32 ? extract32(tms, i, 1) : 0;
            bool tdi_bit = i < 32 ? extract32(tdi, i, 1) : 0;
            uint8_t tdo_bit = jtagm_target_clock(s, tms_bit, tdi_bit);

            if (i < 32 && tdo_bit) {
                tdo_word |= 1u << i;
            }
        }

        trace_linkedsemi_jtagm_transfer(tms, tdi, dw, tdo_word);
        jtagm_fifo_push(&s->tdo_fifo, tdo_word);
    }

    jtagm_update_irq(s);
}

/* ==== Register file ==== */

static uint32_t jtagm_read(LinkedSemiJtagmState *s, hwaddr offset)
{
    uint32_t value = 0;

    switch (offset) {
    case LINKEDSEMI_R_JTAGM_INTR_MSK:
        value = s->intr_msk;
        break;
    case LINKEDSEMI_R_JTAGM_INTR_CLR:
        /* Write-only. */
        break;
    case LINKEDSEMI_R_JTAGM_INTR_STT:
        value = jtagm_intr_raw(s) & s->intr_msk;
        break;
    case LINKEDSEMI_R_JTAGM_INTR_RAW:
        value = jtagm_intr_raw(s);
        break;
    case LINKEDSEMI_R_JTAGM_TMS:
        value = s->tms_wdata;
        break;
    case LINKEDSEMI_R_JTAGM_TDI:
        value = s->tdi_wdata;
        break;
    case LINKEDSEMI_R_JTAGM_DW:
        value = s->dw_wdata;
        break;
    case LINKEDSEMI_R_JTAGM_TDO:
        if (jtagm_fifo_pop(&s->tdo_fifo, &value)) {
            /* Reading TDO may unblock a stalled transfer. */
            jtagm_run(s);
        }
        break;
    case LINKEDSEMI_R_JTAGM_FIFO_PUSH:
        /* Write-only strobes. */
        break;
    case LINKEDSEMI_R_JTAGM_CTRL:
        value = s->ctrl;
        break;
    case LINKEDSEMI_R_JTAGM_TRST:
        value = s->trst_ctl;
        break;
    case LINKEDSEMI_R_JTAGM_FIFO_WREN:
        value = s->fifo_wren;
        break;
    case LINKEDSEMI_R_JTAGM_TDO_FT:
        value = s->tdo_ft;
        break;
    default:
        break;
    }

    return value;
}

static void jtagm_push_fifos(LinkedSemiJtagmState *s, uint32_t value)
{
    if (!(s->fifo_wren & 1)) {
        return;
    }

    if (value & LINKEDSEMI_JTAGM_FIFO_PUSH_TMS) {
        if (!jtagm_fifo_push(&s->tms_fifo, s->tms_wdata)) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: TMS FIFO overflow\n", __func__);
        }
    }
    if (value & LINKEDSEMI_JTAGM_FIFO_PUSH_TDI) {
        if (!jtagm_fifo_push(&s->tdi_fifo, s->tdi_wdata)) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: TDI FIFO overflow\n", __func__);
        }
    }
    if (value & LINKEDSEMI_JTAGM_FIFO_PUSH_DW) {
        if (!jtagm_fifo_push(&s->dw_fifo,
                             s->dw_wdata & LINKEDSEMI_JTAGM_DW_MASK)) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: DW FIFO overflow\n", __func__);
        }
    }
}

static void jtagm_write(LinkedSemiJtagmState *s, hwaddr offset, uint32_t value)
{
    switch (offset) {
    case LINKEDSEMI_R_JTAGM_INTR_MSK:
        s->intr_msk = value & LINKEDSEMI_JTAGM_INTR_BITS;
        jtagm_update_irq(s);
        break;
    case LINKEDSEMI_R_JTAGM_INTR_CLR:
        /*
         * The raw bits are live FIFO status, so clearing them cannot override
         * a still-true condition.  The write is accepted like the hardware
         * register but has no lasting effect.
         */
        break;
    case LINKEDSEMI_R_JTAGM_INTR_STT:
    case LINKEDSEMI_R_JTAGM_INTR_RAW:
    case LINKEDSEMI_R_JTAGM_TDO:
        /* Read-only. */
        break;
    case LINKEDSEMI_R_JTAGM_TMS:
        s->tms_wdata = value;
        break;
    case LINKEDSEMI_R_JTAGM_TDI:
        s->tdi_wdata = value;
        break;
    case LINKEDSEMI_R_JTAGM_DW:
        s->dw_wdata = value & LINKEDSEMI_JTAGM_DW_MASK;
        break;
    case LINKEDSEMI_R_JTAGM_FIFO_PUSH:
        jtagm_push_fifos(s, value);
        jtagm_update_irq(s);
        break;
    case LINKEDSEMI_R_JTAGM_CTRL:
        s->ctrl = value & LINKEDSEMI_JTAGM_CTRL_WMASK;
        break;
    case LINKEDSEMI_R_JTAGM_TRST:
        s->trst_ctl = value & 1;
        /* TRST is active low: 0 asserts reset, 1 releases it. */
        jtagm_target_set_trst(s, !s->trst_ctl);
        break;
    case LINKEDSEMI_R_JTAGM_FIFO_WREN:
        s->fifo_wren = value & 1;
        if (!s->fifo_wren) {
            jtagm_run(s);
        }
        break;
    case LINKEDSEMI_R_JTAGM_TDO_FT:
        s->tdo_ft = value & LINKEDSEMI_JTAGM_TDO_FT_MASK;
        jtagm_update_irq(s);
        break;
    default:
        break;
    }
}

static uint64_t linkedsemi_jtagm_read(void *opaque, hwaddr offset,
                                      unsigned size)
{
    LinkedSemiJtagmState *s = LINKEDSEMI_JTAGM(opaque);
    uint32_t value;

    if ((offset & 3) || offset >= LINKEDSEMI_JTAGM_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: bad read at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        value = 0;
    } else {
        value = jtagm_read(s, offset);
    }

    trace_linkedsemi_jtagm_read(offset, value);
    return value;
}

static void linkedsemi_jtagm_write(void *opaque, hwaddr offset,
                                   uint64_t value, unsigned size)
{
    LinkedSemiJtagmState *s = LINKEDSEMI_JTAGM(opaque);

    trace_linkedsemi_jtagm_write(offset, (uint32_t)value);

    if ((offset & 3) || offset >= LINKEDSEMI_JTAGM_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: bad write at 0x%04" HWADDR_PRIx "\n",
                      __func__, offset);
        return;
    }

    jtagm_write(s, offset, (uint32_t)value);
}

static const MemoryRegionOps linkedsemi_jtagm_ops = {
    .read = linkedsemi_jtagm_read,
    .write = linkedsemi_jtagm_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
    .impl = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
};

/* ==== QOM plumbing ==== */

static void linkedsemi_jtagm_reset(DeviceState *dev)
{
    LinkedSemiJtagmState *s = LINKEDSEMI_JTAGM(dev);

    jtagm_fifo_reset(&s->tms_fifo);
    jtagm_fifo_reset(&s->tdi_fifo);
    jtagm_fifo_reset(&s->dw_fifo);
    jtagm_fifo_reset(&s->tdo_fifo);

    s->tms_wdata = 0;
    s->tdi_wdata = 0;
    s->dw_wdata = 0;
    s->intr_msk = 0;
    s->ctrl = LINKEDSEMI_JTAGM_CTRL_RESET;
    s->trst_ctl = 0;
    s->fifo_wren = 0;
    s->tdo_ft = LINKEDSEMI_JTAGM_TDO_FT_RESET;

    /* TRST resets the peer TAP; reset state is asserted (low). */
    jtagm_target_set_trst(s, true);
    qemu_set_irq(s->irq, 0);
}

static void linkedsemi_jtagm_realize(DeviceState *dev, Error **errp)
{
    LinkedSemiJtagmState *s = LINKEDSEMI_JTAGM(dev);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    if (s->target && !object_dynamic_cast(s->target, TYPE_JTAG_TARGET)) {
        error_setg(errp, "linkedsemi-jtagm: target does not implement %s",
                   TYPE_JTAG_TARGET);
        return;
    }

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_jtagm_ops, s,
                          TYPE_LINKEDSEMI_JTAGM,
                          LINKEDSEMI_JTAGM_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);
}

static const VMStateDescription vmstate_jtagm_fifo = {
    .name = "jtagm-fifo",
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32_ARRAY(data, JtagmFifo,
                             LINKEDSEMI_JTAGM_FIFO_DEPTH),
        VMSTATE_UINT32(head, JtagmFifo),
        VMSTATE_UINT32(tail, JtagmFifo),
        VMSTATE_UINT32(count, JtagmFifo),
        VMSTATE_END_OF_LIST()
    },
};

static const VMStateDescription vmstate_linkedsemi_jtagm = {
    .name = TYPE_LINKEDSEMI_JTAGM,
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_STRUCT(tms_fifo, LinkedSemiJtagmState, 1,
                       vmstate_jtagm_fifo, JtagmFifo),
        VMSTATE_STRUCT(tdi_fifo, LinkedSemiJtagmState, 1,
                       vmstate_jtagm_fifo, JtagmFifo),
        VMSTATE_STRUCT(dw_fifo, LinkedSemiJtagmState, 1,
                       vmstate_jtagm_fifo, JtagmFifo),
        VMSTATE_STRUCT(tdo_fifo, LinkedSemiJtagmState, 1,
                       vmstate_jtagm_fifo, JtagmFifo),
        VMSTATE_UINT32(tms_wdata, LinkedSemiJtagmState),
        VMSTATE_UINT32(tdi_wdata, LinkedSemiJtagmState),
        VMSTATE_UINT32(dw_wdata, LinkedSemiJtagmState),
        VMSTATE_UINT32(intr_msk, LinkedSemiJtagmState),
        VMSTATE_UINT32(ctrl, LinkedSemiJtagmState),
        VMSTATE_UINT32(trst_ctl, LinkedSemiJtagmState),
        VMSTATE_UINT32(fifo_wren, LinkedSemiJtagmState),
        VMSTATE_UINT32(tdo_ft, LinkedSemiJtagmState),
        VMSTATE_END_OF_LIST()
    },
};

static Property linkedsemi_jtagm_properties[] = {
    DEFINE_PROP_LINK("target", LinkedSemiJtagmState, target,
                     TYPE_JTAG_TARGET, Object *),
    DEFINE_PROP_END_OF_LIST(),
};

static void linkedsemi_jtagm_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = linkedsemi_jtagm_realize;
    dc->reset = linkedsemi_jtagm_reset;
    dc->vmsd = &vmstate_linkedsemi_jtagm;
    device_class_set_props(dc, linkedsemi_jtagm_properties);
}

static const TypeInfo linkedsemi_jtagm_info = {
    .name = TYPE_LINKEDSEMI_JTAGM,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedSemiJtagmState),
    .class_init = linkedsemi_jtagm_class_init,
};

static void linkedsemi_jtagm_register_types(void)
{
    type_register_static(&linkedsemi_jtagm_info);
}

type_init(linkedsemi_jtagm_register_types)

DeviceState *linkedsemi_jtagm_create(hwaddr base, qemu_irq irq,
                                     Object *target)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_JTAGM);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    if (target) {
        object_property_set_link(OBJECT(dev), "target", target, &error_fatal);
    }
    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, base);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

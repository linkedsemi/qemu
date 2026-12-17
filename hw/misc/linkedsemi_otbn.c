/*
 * Linkedsemi CMU910PIX CALC_OTBN (OpenTitan Big Number accelerator).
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
#include "migration/vmstate.h"
#include "hw/misc/linkedsemi_otbn.h"
#include "hw/qdev-properties.h"
#include "hw/irq.h"

/*
 * What is modelled
 * ----------------
 * The OTBN wrapper as UM V0.6 §3.52 (p.4947-4951) describes it: 11 control
 * registers in 0x0000-0x3fff, an IMEM window at 0x4000 and a DMEM window at
 * 0x8000, plus the single "done" interrupt (PLIC 138).  The kernel
 * driver (data-sheet/drivers/linkedsemi-otbn.c) treats STATUS == 0 as
 * idle and returns -EBUSY from its IMEM/DMEM ioctls otherwise, so that
 * is the state the model returns to after every command.
 *
 * The instruction set is *not* executed.  OTBN is a coprocessor that runs a
 * program out of IMEM, so a faithful model would need its ISA; instead the
 * command interface is modelled as a small state machine:
 *
 *   CMD 0xd8 EXECUTE        IDLE -> BUSY_EXECUTE       -> IDLE + done
 *   CMD 0xc3 SEC_WIPE_DMEM  IDLE -> BUSY_SEC_WIPE_DMEM -> IDLE + done, DMEM 0
 *   CMD 0x1e SEC_WIPE_IMEM  IDLE -> BUSY_SEC_WIPE_IMEM -> IDLE + done, IMEM 0
 *   CMD 0xa6 RESUME         acts only from PAUSED (never entered here)
 *
 * After reset STATUS reads BUSY_SEC_WIPE_INT (0x04) and turns into IDLE on its
 * own once the internal state has been wiped (LINKEDSEMI_OTBN_RESET_WIPE_US by
 * default, reset-wipe-us=0 to complete at once), matching the hardware's
 * post-reset wipe.  A window access while the core is busy is dropped and
 * raises a fatal ILLEGAL_BUS_ACCESS, which locks the core until the next reset.
 *
 * The CMD and STATUS encodings are not in the manual (it only says "command"
 * and gives the 0x04 reset value); they come from the OpenTitan reference kept
 * in data-sheet/reference/otbn.hjson.
 *
 * Not modelled (all flagged in docs/system/riscv/cmu910-otbn.md):
 *   - the ISA and therefore any real RSA/ECC result: EXECUTE completes with
 *     INSN_CNT = 0 and DMEM untouched;
 *   - the window sizes are the real ones (8 KiB IMEM, 3 KiB visible
 *     DMEM), matching the driver and the DT binding; see the header;
 *   - LOAD_CHECKSUM is plain storage even though the hardware updates it on
 *     memory writes;
 *   - ALERT_TEST writes are accepted and ignored (no alert channels);
 *   - the second interrupt of the block, cpu_otbn_sysc_intr (PLIC 175), has no
 *     documented source and is not modelled.
 */

/* Command latency; the driver waits up to OTBN_DEFAULT_TIMEOUT_MS */
#define LINKEDSEMI_OTBN_CMD_DELAY_NS  1000000

/*
 * Post-reset wipe of the internal state.  The manual's STATUS reset value is
 * BUSY_SEC_WIPE_INT (0x04, p.4949) and the hardware leaves it on its own; the
 * model keeps it for this long by default.  The reset-wipe-us property
 * overrides it, and 0 makes the wipe complete at once.
 */
#define LINKEDSEMI_OTBN_RESET_WIPE_US 1000

/* ==== helper function ==== */
static void linkedsemi_otbn_update_irq(LinkedsemiOtbnState *s)
{
    bool level = (s->intr_state & s->intr_enable &
                  R_LINKEDSEMI_OTBN_INTR_STATE_DONE_MASK) != 0;

    qemu_set_irq(s->irq, level);
}

/*
 * A fatal error is recorded in ERR_BITS and, for the eight fatal kinds, also in
 * FATAL_ALERT_CAUSE; the core then stays LOCKED until the next reset
 * (otbn.hjson, STATUS.LOCKED).
 */
static void linkedsemi_otbn_fatal(LinkedsemiOtbnState *s, unsigned bit)
{
    s->err_bits |= BIT(bit);
    if (bit >= LS_OTBN_FATAL_ERR_FIRST) {
        s->fatal_alert_cause |= BIT(bit - LS_OTBN_FATAL_ERR_FIRST);
    }
    s->status = LS_OTBN_STATUS_LOCKED;
}

static void linkedsemi_otbn_start(LinkedsemiOtbnState *s, uint32_t status)
{
    s->status = status;
    timer_mod(s->timer,
              qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
              LINKEDSEMI_OTBN_CMD_DELAY_NS);
}

/* Whether a guest loaded anything into IMEM (drives the no-ISA warning) */
static bool linkedsemi_otbn_imem_loaded(LinkedsemiOtbnState *s)
{
    unsigned i;

    for (i = 0; i < LINKEDSEMI_OTBN_IMEM_WORDS; i++) {
        if (s->imem_words[i]) {
            return true;
        }
    }

    return false;
}

static void linkedsemi_otbn_cmd_write(LinkedsemiOtbnState *s, uint32_t value)
{
    uint32_t cmd = FIELD_EX32(value, LINKEDSEMI_OTBN_CMD, CMD);

    switch (cmd) {
    case LS_OTBN_CMD_EXECUTE:
    case LS_OTBN_CMD_SEC_WIPE_DMEM:
    case LS_OTBN_CMD_SEC_WIPE_IMEM:
        /* "take only effect if OTBN is idle" (otbn.hjson) */
        if (s->status != LS_OTBN_STATUS_IDLE) {
            return;
        }
        if (cmd == LS_OTBN_CMD_EXECUTE && !s->warned_no_isa &&
            linkedsemi_otbn_imem_loaded(s)) {
            s->warned_no_isa = true;
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: the OTBN instruction set is not emulated, so "
                          "the program in IMEM is not executed and DMEM "
                          "keeps the loaded input\n", __func__);
        }
        linkedsemi_otbn_start(s, cmd == LS_OTBN_CMD_EXECUTE ?
                                 LS_OTBN_STATUS_BUSY_EXECUTE :
                              cmd == LS_OTBN_CMD_SEC_WIPE_DMEM ?
                                 LS_OTBN_STATUS_BUSY_SEC_WIPE_DMEM :
                                 LS_OTBN_STATUS_BUSY_SEC_WIPE_IMEM);
        break;
    case LS_OTBN_CMD_RESUME:
        /* only acts on a paused program, which this model never produces */
        if (s->status != LS_OTBN_STATUS_PAUSED) {
            return;
        }
        linkedsemi_otbn_start(s, LS_OTBN_STATUS_BUSY_EXECUTE);
        break;
    default:
        /* "Unrecognized commands are ignored" (otbn.hjson) */
        break;
    }
}

/* Timer callback: the operation in flight finished. */
static void linkedsemi_otbn_timeout(void *opaque)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);

    switch (s->status) {
    case LS_OTBN_STATUS_BUSY_SEC_WIPE_INT:
        /* the post-reset wipe is not a command, so it raises no interrupt */
        s->status = LS_OTBN_STATUS_IDLE;
        break;
    case LS_OTBN_STATUS_BUSY_EXECUTE:
        /* the instruction stream is not executed, so nothing was counted */
        s->insn_cnt = 0;
        s->status = LS_OTBN_STATUS_IDLE;
        s->intr_state |= R_LINKEDSEMI_OTBN_INTR_STATE_DONE_MASK;
        break;
    case LS_OTBN_STATUS_BUSY_SEC_WIPE_DMEM:
        memset(s->dmem_words, 0, sizeof(s->dmem_words));
        s->status = LS_OTBN_STATUS_IDLE;
        s->intr_state |= R_LINKEDSEMI_OTBN_INTR_STATE_DONE_MASK;
        break;
    case LS_OTBN_STATUS_BUSY_SEC_WIPE_IMEM:
        memset(s->imem_words, 0, sizeof(s->imem_words));
        s->status = LS_OTBN_STATUS_IDLE;
        s->intr_state |= R_LINKEDSEMI_OTBN_INTR_STATE_DONE_MASK;
        break;
    default:
        break;
    }

    linkedsemi_otbn_update_irq(s);
}

/* ==== control registers ==== */
static uint64_t linkedsemi_otbn_csr_read(void *opaque, hwaddr offset,
                                         unsigned size)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);
    uint32_t value;

    switch (offset) {
    case LINKEDSEMI_R_OTBN_INTR_STATE:
        value = s->intr_state;
        break;
    case LINKEDSEMI_R_OTBN_INTR_ENABLE:
        value = s->intr_enable;
        break;
    case LINKEDSEMI_R_OTBN_CTRL:
        value = s->ctrl;
        break;
    case LINKEDSEMI_R_OTBN_STATUS:
        value = FIELD_DP32(0, LINKEDSEMI_OTBN_STATUS, STATUS, s->status);
        break;
    case LINKEDSEMI_R_OTBN_ERR_BITS:
        value = s->err_bits & LS_OTBN_ERR_BITS_WMASK;
        break;
    case LINKEDSEMI_R_OTBN_FATAL_ALERT_CAUSE:
        value = s->fatal_alert_cause & LS_OTBN_FATAL_CAUSE_WMASK;
        break;
    case LINKEDSEMI_R_OTBN_INSN_CNT:
        value = s->insn_cnt;
        break;
    case LINKEDSEMI_R_OTBN_LOAD_CHECKSUM:
        value = s->load_checksum;
        break;
    case LINKEDSEMI_R_OTBN_INTR_TEST:
    case LINKEDSEMI_R_OTBN_ALERT_TEST:
    case LINKEDSEMI_R_OTBN_CMD:
        /* write-only registers read as zero */
        value = 0;
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: read of undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        value = 0;
        break;
    }

    return value;
}

static void linkedsemi_otbn_csr_write(void *opaque, hwaddr offset,
                                      uint64_t data, unsigned size)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);
    uint32_t value = (uint32_t)data;

    switch (offset) {
    case LINKEDSEMI_R_OTBN_INTR_STATE:
        /* write one to clear (UM §3.52.2.1) */
        s->intr_state &= ~(value & R_LINKEDSEMI_OTBN_INTR_STATE_DONE_MASK);
        linkedsemi_otbn_update_irq(s);
        break;
    case LINKEDSEMI_R_OTBN_INTR_ENABLE:
        s->intr_enable = value & R_LINKEDSEMI_OTBN_INTR_ENABLE_DONE_MASK;
        linkedsemi_otbn_update_irq(s);
        break;
    case LINKEDSEMI_R_OTBN_INTR_TEST:
        /* "write 1 to force INTR_STATE.done to 1" */
        if (value & R_LINKEDSEMI_OTBN_INTR_TEST_DONE_MASK) {
            s->intr_state |= R_LINKEDSEMI_OTBN_INTR_STATE_DONE_MASK;
            linkedsemi_otbn_update_irq(s);
        }
        break;
    case LINKEDSEMI_R_OTBN_ALERT_TEST:
        /* the alert channels are not modelled; the write is accepted */
        break;
    case LINKEDSEMI_R_OTBN_CMD:
        linkedsemi_otbn_cmd_write(s, value);
        break;
    case LINKEDSEMI_R_OTBN_CTRL:
        /* "writes are ignored if OTBN is not idle" (p.4948) */
        if (s->status == LS_OTBN_STATUS_IDLE) {
            s->ctrl = value &
                      R_LINKEDSEMI_OTBN_CTRL_SOFTWARE_ERRS_FATAL_MASK;
        }
        break;
    case LINKEDSEMI_R_OTBN_ERR_BITS:
        /* "write any value to clear" (otbn.hjson) */
        s->err_bits = 0;
        break;
    case LINKEDSEMI_R_OTBN_INSN_CNT:
        /* same clear-on-any-write behaviour */
        s->insn_cnt = 0;
        break;
    case LINKEDSEMI_R_OTBN_LOAD_CHECKSUM:
        s->load_checksum = value;
        break;
    case LINKEDSEMI_R_OTBN_STATUS:
    case LINKEDSEMI_R_OTBN_FATAL_ALERT_CAUSE:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to read-only register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        break;
    }
}

/* ==== IMEM / DMEM windows ==== */
/*
 * UM §3.52.2.12/2.13: the windows are only reachable while the core
 * is idle.  While it is busy the access is dropped and additionally raises a
 * fatal ILLEGAL_BUS_ACCESS; while it is locked the access is dropped silently.
 */
static bool linkedsemi_otbn_window_access(LinkedsemiOtbnState *s)
{
    switch (s->status) {
    case LS_OTBN_STATUS_IDLE:
        return true;
    case LS_OTBN_STATUS_LOCKED:
        return false;
    default:
        linkedsemi_otbn_fatal(s, LS_OTBN_ERR_ILLEGAL_BUS_ACCESS);
        return false;
    }
}

static uint64_t linkedsemi_otbn_imem_read(void *opaque, hwaddr offset,
                                          unsigned size)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);

    if (!linkedsemi_otbn_window_access(s)) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: IMEM read while OTBN is not idle at 0x%04"
                      HWADDR_PRIx " (size %u)\n", __func__, offset, size);
        return 0;
    }

    return s->imem_words[offset >> 2];
}

static void linkedsemi_otbn_imem_write(void *opaque, hwaddr offset,
                                       uint64_t data, unsigned size)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);

    if (!linkedsemi_otbn_window_access(s)) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: IMEM write while OTBN is not idle at 0x%04"
                      HWADDR_PRIx " (size %u)\n", __func__, offset, size);
        return;
    }

    s->imem_words[offset >> 2] = (uint32_t)data;
}

static uint64_t linkedsemi_otbn_dmem_read(void *opaque, hwaddr offset,
                                          unsigned size)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);

    if (!linkedsemi_otbn_window_access(s)) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: DMEM read while OTBN is not idle at 0x%04"
                      HWADDR_PRIx " (size %u)\n", __func__, offset, size);
        return 0;
    }

    return s->dmem_words[offset >> 2];
}

static void linkedsemi_otbn_dmem_write(void *opaque, hwaddr offset,
                                       uint64_t data, unsigned size)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);

    if (!linkedsemi_otbn_window_access(s)) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: DMEM write while OTBN is not idle at 0x%04"
                      HWADDR_PRIx " (size %u)\n", __func__, offset, size);
        return;
    }

    s->dmem_words[offset >> 2] = (uint32_t)data;
}

/* The wrapper is 32 bit wide throughout: no byte or halfword accesses. */
#define LINKEDSEMI_OTBN_OPS(_read, _write, _name)                       \
    static const MemoryRegionOps _name = {                              \
        .read = _read,                                                  \
        .write = _write,                                                \
        .endianness = DEVICE_LITTLE_ENDIAN,                             \
        .valid = {                                                      \
            .min_access_size = 4,                                       \
            .max_access_size = 4,                                       \
            .unaligned = false,                                         \
        },                                                              \
    }

LINKEDSEMI_OTBN_OPS(linkedsemi_otbn_csr_read, linkedsemi_otbn_csr_write,
                    linkedsemi_otbn_csr_ops);
LINKEDSEMI_OTBN_OPS(linkedsemi_otbn_imem_read, linkedsemi_otbn_imem_write,
                    linkedsemi_otbn_imem_ops);
LINKEDSEMI_OTBN_OPS(linkedsemi_otbn_dmem_read, linkedsemi_otbn_dmem_write,
                    linkedsemi_otbn_dmem_ops);

/* ==== QOM ==== */
static void linkedsemi_otbn_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(dev);

    memory_region_init(&s->iomem, OBJECT(s), TYPE_LINKEDSEMI_OTBN,
                       LINKEDSEMI_OTBN_MMIO_SIZE);
    memory_region_init_io(&s->csr, OBJECT(s), &linkedsemi_otbn_csr_ops, s,
                          TYPE_LINKEDSEMI_OTBN ".csr",
                          LINKEDSEMI_OTBN_CSR_SIZE);
    memory_region_init_io(&s->imem, OBJECT(s), &linkedsemi_otbn_imem_ops, s,
                          TYPE_LINKEDSEMI_OTBN ".imem",
                          LINKEDSEMI_OTBN_IMEM_SIZE);
    memory_region_init_io(&s->dmem, OBJECT(s), &linkedsemi_otbn_dmem_ops, s,
                          TYPE_LINKEDSEMI_OTBN ".dmem",
                          LINKEDSEMI_OTBN_DMEM_SIZE);
    memory_region_add_subregion(&s->iomem, 0, &s->csr);
    memory_region_add_subregion(&s->iomem, LINKEDSEMI_OTBN_IMEM_OFF,
                                &s->imem);
    memory_region_add_subregion(&s->iomem, LINKEDSEMI_OTBN_DMEM_OFF,
                                &s->dmem);

    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, linkedsemi_otbn_timeout, s);
}

static void linkedsemi_otbn_unrealize(DeviceState *dev)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(dev);

    timer_free(s->timer);
}

static void linkedsemi_otbn_reset(DeviceState *dev)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(dev);

    timer_del(s->timer);

    s->intr_state = 0;
    s->intr_enable = 0;
    s->ctrl = 0;
    s->err_bits = 0;
    s->fatal_alert_cause = 0;
    s->insn_cnt = 0;
    s->load_checksum = 0;

    memset(s->imem_words, 0, sizeof(s->imem_words));
    memset(s->dmem_words, 0, sizeof(s->dmem_words));

    /*
     * STATUS resets to BUSY_SEC_WIPE_INT (0x04) and becomes IDLE once
     * the core has wiped its internal state.  That wipe is not a command, so
     * it raises no interrupt.  reset-wipe-us selects how long the 0x04 value
     * stays readable (LINKEDSEMI_OTBN_RESET_WIPE_US by default, 0 = complete
     * at once).
     */
    if (s->reset_wipe_us) {
        s->status = LS_OTBN_STATUS_BUSY_SEC_WIPE_INT;
        timer_mod(s->timer,
                  qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                  (int64_t)s->reset_wipe_us * 1000);
    } else {
        s->status = LS_OTBN_STATUS_IDLE;
    }

    linkedsemi_otbn_update_irq(s);
}

static int linkedsemi_otbn_post_load(void *opaque, int version_id)
{
    LinkedsemiOtbnState *s = LINKEDSEMI_OTBN(opaque);

    /* an operation was in flight: let it finish on the destination */
    if (s->status != LS_OTBN_STATUS_IDLE &&
        s->status != LS_OTBN_STATUS_LOCKED &&
        s->status != LS_OTBN_STATUS_PAUSED) {
        timer_mod(s->timer,
                  qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                  LINKEDSEMI_OTBN_CMD_DELAY_NS);
    }

    linkedsemi_otbn_update_irq(s);

    return 0;
}

static const VMStateDescription vmstate_linkedsemi_otbn = {
    .name = TYPE_LINKEDSEMI_OTBN,
    .version_id = 1,
    .minimum_version_id = 1,
    .post_load = linkedsemi_otbn_post_load,
    .fields = (VMStateField[]) {
        VMSTATE_UINT32(intr_state, LinkedsemiOtbnState),
        VMSTATE_UINT32(intr_enable, LinkedsemiOtbnState),
        VMSTATE_UINT32(ctrl, LinkedsemiOtbnState),
        VMSTATE_UINT32(status, LinkedsemiOtbnState),
        VMSTATE_UINT32(err_bits, LinkedsemiOtbnState),
        VMSTATE_UINT32(fatal_alert_cause, LinkedsemiOtbnState),
        VMSTATE_UINT32(insn_cnt, LinkedsemiOtbnState),
        VMSTATE_UINT32(load_checksum, LinkedsemiOtbnState),
        VMSTATE_UINT32_ARRAY(imem_words, LinkedsemiOtbnState,
                             LINKEDSEMI_OTBN_IMEM_WORDS),
        VMSTATE_UINT32_ARRAY(dmem_words, LinkedsemiOtbnState,
                             LINKEDSEMI_OTBN_DMEM_WORDS),
        VMSTATE_END_OF_LIST()
    },
};

static Property linkedsemi_otbn_properties[] = {
    /*
     * How long the manual's post-reset BUSY_SEC_WIPE_INT (0x04) stays readable,
     * in microseconds; the default matches the modelled 1 ms command latency.
     * Set it to 0 to skip the wipe and reset straight into IDLE, which only
     * guests that touch IMEM/DMEM without polling STATUS need.
     */
    DEFINE_PROP_UINT32("reset-wipe-us", LinkedsemiOtbnState, reset_wipe_us,
                       LINKEDSEMI_OTBN_RESET_WIPE_US),
    DEFINE_PROP_END_OF_LIST(),
};

static void linkedsemi_otbn_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX CALC_OTBN (OpenTitan Big Number)";
    dc->realize = linkedsemi_otbn_realize;
    dc->unrealize = linkedsemi_otbn_unrealize;
    dc->reset = linkedsemi_otbn_reset;
    dc->vmsd = &vmstate_linkedsemi_otbn;
    device_class_set_props(dc, linkedsemi_otbn_properties);
}

static const TypeInfo linkedsemi_otbn_info = {
    .name          = TYPE_LINKEDSEMI_OTBN,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedsemiOtbnState),
    .class_init    = linkedsemi_otbn_class_init,
};

static void linkedsemi_otbn_register_types(void)
{
    type_register_static(&linkedsemi_otbn_info);
}

type_init(linkedsemi_otbn_register_types)

DeviceState *linkedsemi_otbn_create(hwaddr addr, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_OTBN);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

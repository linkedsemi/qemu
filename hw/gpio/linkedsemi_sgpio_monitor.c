/*
 * Linkedsemi CMU910PIX SGPIO monitor emulation (Slave Serial GPIO).
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qemu/bitops.h"
#include "qapi/error.h"
#include "migration/vmstate.h"
#include "hw/gpio/linkedsemi_sgpio_monitor.h"
#include "hw/irq.h"
#include "hw/qdev-properties.h"

/*
 * What is modelled
 * ----------------
 * All 8 registers of UM V0.6 §3.43 (p.4901-4902): six read-only frame words
 * (INITIATOR0..2 = SDataOut side, TARGET0..2 = SDataIn side), SLAVE_STATUS
 * with the sampling controls plus VALID_FRAME, and SLAVE_INTR with the
 * new-frame write-one-to-clear flag.
 *
 * Frame model (the manual gives field names only, so this is documented
 * guesswork, kept in sync with docs/system/riscv/cmu910-sgpio-monitor.md):
 *   - the monitor watches the on-chip SGPIO master and captures its first
 *     three groups (96 bit = 32 drives x 3 bit, the SFF-8485/8489 frame
 *     size); master groups 3..7 are outside the observed window;
 *   - a frame is complete once groups 0, 1 and 2 have all been written,
 *     which raises NEW_FRAME;
 *   - DATA_UPD selects live update versus latch at frame end, ORDER selects
 *     OR-ing the new frame into the old one versus replacing it;
 *   - SFF-8485 puts a vendor specific four bit pattern right after SLoad;
 *     the master model has no SLoad line, so the detected pattern is taken
 *     from the first four bits of the captured frame and VALID_FRAME reports
 *     whether it matches SLOAD_PATTERN;
 *   - CAP_DLY/CPOL/CPHA0/CPHA1 are stored only: there is no SClock waveform
 *     to sample against (same granularity as the master's CLOCK_DIV).
 */

/* ==== helper function ==== */
static void linkedsemi_sgpio_monitor_update_irq(LinkedsemiSGPIOMonitorState *s)
{
    bool pending = (s->slave_intr &
                    R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_INTR_EN_MASK) &&
                   (s->slave_intr &
                    R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_NEW_FRAME_MASK);

    qemu_set_irq(s->irq, pending);
}

static uint32_t linkedsemi_sgpio_monitor_status_read(LinkedsemiSGPIOMonitorState *s)
{
    return (s->slave_status & LINKEDSEMI_SGPIO_MON_STATUS_WMASK) |
           (s->valid_frame ?
            R_LINKEDSEMI_SGPIO_MON_SLAVE_STATUS_VALID_FRAME_MASK : 0);
}

/* Latch the frame that just finished and raise NEW_FRAME. */
static void linkedsemi_sgpio_monitor_frame_complete(LinkedsemiSGPIOMonitorState *s)
{
    bool live = FIELD_EX32(s->slave_status,
                           LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, DATA_UPD);
    bool order = FIELD_EX32(s->slave_status,
                            LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, ORDER);
    unsigned i;

    for (i = 0; i < LINKEDSEMI_SGPIO_MON_WORDS; i++) {
        if (!live) {
            s->initiator[i] = order ?
                s->initiator[i] | s->shadow_initiator[i] :
                s->shadow_initiator[i];
        }
        s->target[i] = order ?
            s->target[i] | s->shadow_target[i] : s->shadow_target[i];
    }

    s->frame_seen = true;
    s->valid_frame = (s->initiator[0] & 0xf) ==
                     FIELD_EX32(s->slave_status,
                                LINKEDSEMI_SGPIO_MON_SLAVE_STATUS,
                                SLOAD_PATTERN);
    s->slave_intr |= R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_NEW_FRAME_MASK;
    linkedsemi_sgpio_monitor_update_irq(s);
}

/* Called by the observed master for each output frame word (SDataOut). */
void linkedsemi_sgpio_monitor_observe_data(LinkedsemiSGPIOMonitorState *s,
                                           unsigned group, uint32_t value)
{
    if (!FIELD_EX32(s->slave_status, LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, EN) ||
        group >= LINKEDSEMI_SGPIO_MON_WORDS) {
        return;
    }

    s->shadow_initiator[group] = value;
    if (FIELD_EX32(s->slave_status,
                   LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, DATA_UPD)) {
        s->initiator[group] =
            FIELD_EX32(s->slave_status,
                       LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, ORDER) ?
            s->initiator[group] | value : value;
    }

    s->painted |= BIT(group);
    if (s->painted == (BIT(LINKEDSEMI_SGPIO_MON_WORDS) - 1)) {
        s->painted = 0;
        linkedsemi_sgpio_monitor_frame_complete(s);
    }
}

/* Called by the observed master for each input frame word (SDataIn). */
void linkedsemi_sgpio_monitor_observe_input(LinkedsemiSGPIOMonitorState *s,
                                            unsigned group, uint32_t value)
{
    if (!FIELD_EX32(s->slave_status, LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, EN) ||
        group >= LINKEDSEMI_SGPIO_MON_WORDS) {
        return;
    }

    s->shadow_target[group] = value;
    if (FIELD_EX32(s->slave_status,
                   LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, DATA_UPD)) {
        s->target[group] =
            FIELD_EX32(s->slave_status,
                       LINKEDSEMI_SGPIO_MON_SLAVE_STATUS, ORDER) ?
            s->target[group] | value : value;
    }
}

/* ==== MMIO ==== */
static uint64_t linkedsemi_sgpio_monitor_read(void *opaque, hwaddr offset,
                                              unsigned size)
{
    LinkedsemiSGPIOMonitorState *s = LINKEDSEMI_SGPIO_MONITOR(opaque);

    if (offset >= LINKEDSEMI_SGPIO_MON_REG_END) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: read of undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return 0;
    }

    switch (offset) {
    case LINKEDSEMI_R_SGPIO_MON_INITIATOR(0) ...
         LINKEDSEMI_R_SGPIO_MON_INITIATOR(LINKEDSEMI_SGPIO_MON_WORDS - 1):
        return s->initiator[(offset -
                             LINKEDSEMI_R_SGPIO_MON_INITIATOR(0)) >> 2];
    case LINKEDSEMI_R_SGPIO_MON_TARGET(0) ...
         LINKEDSEMI_R_SGPIO_MON_TARGET(LINKEDSEMI_SGPIO_MON_WORDS - 1):
        return s->target[(offset - LINKEDSEMI_R_SGPIO_MON_TARGET(0)) >> 2];
    case LINKEDSEMI_R_SGPIO_MON_SLAVE_STATUS:
        return linkedsemi_sgpio_monitor_status_read(s);
    case LINKEDSEMI_R_SGPIO_MON_SLAVE_INTR:
        return s->slave_intr;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: read of undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return 0;
    }
}

static void linkedsemi_sgpio_monitor_write(void *opaque, hwaddr offset,
                                           uint64_t data, unsigned size)
{
    LinkedsemiSGPIOMonitorState *s = LINKEDSEMI_SGPIO_MONITOR(opaque);
    uint32_t value = (uint32_t)data;

    if (offset >= LINKEDSEMI_SGPIO_MON_REG_END) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return;
    }

    switch (offset) {
    case LINKEDSEMI_R_SGPIO_MON_INITIATOR(0) ...
         LINKEDSEMI_R_SGPIO_MON_TARGET(LINKEDSEMI_SGPIO_MON_WORDS - 1):
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to read-only frame word at 0x%04" HWADDR_PRIx
                      "\n", __func__, offset);
        break;
    case LINKEDSEMI_R_SGPIO_MON_SLAVE_STATUS:
        if (value & ~LINKEDSEMI_SGPIO_MON_STATUS_WMASK) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: slave_status reserved bits are read only, "
                          "dropping 0x%08" PRIx32 "\n", __func__,
                          value & ~LINKEDSEMI_SGPIO_MON_STATUS_WMASK);
        }
        s->slave_status = value & LINKEDSEMI_SGPIO_MON_STATUS_WMASK;
        break;
    case LINKEDSEMI_R_SGPIO_MON_SLAVE_INTR:
        if (value & ~LINKEDSEMI_SGPIO_MON_INTR_WMASK) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: slave_intr reserved bits are read only, "
                          "dropping 0x%08" PRIx32 "\n", __func__,
                          value & ~LINKEDSEMI_SGPIO_MON_INTR_WMASK);
        }
        /* new_frame is write one to clear, intr_en is plain read/write */
        if (value & R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_NEW_FRAME_MASK) {
            s->slave_intr &= ~R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_NEW_FRAME_MASK;
        }
        s->slave_intr = (s->slave_intr &
                         R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_NEW_FRAME_MASK) |
                        (value &
                         R_LINKEDSEMI_SGPIO_MON_SLAVE_INTR_INTR_EN_MASK);
        linkedsemi_sgpio_monitor_update_irq(s);
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        break;
    }
}

static const MemoryRegionOps linkedsemi_sgpio_monitor_ops = {
    .read = linkedsemi_sgpio_monitor_read,
    .write = linkedsemi_sgpio_monitor_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/* ==== QOM ==== */
static void linkedsemi_sgpio_monitor_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedsemiSGPIOMonitorState *s = LINKEDSEMI_SGPIO_MONITOR(dev);

    memory_region_init_io(&s->iomem, OBJECT(s),
                          &linkedsemi_sgpio_monitor_ops, s,
                          TYPE_LINKEDSEMI_SGPIO_MONITOR,
                          LINKEDSEMI_SGPIO_MON_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);
}

static void linkedsemi_sgpio_monitor_reset(DeviceState *dev)
{
    LinkedsemiSGPIOMonitorState *s = LINKEDSEMI_SGPIO_MONITOR(dev);

    memset(s->initiator, 0, sizeof(s->initiator));
    memset(s->target, 0, sizeof(s->target));
    memset(s->shadow_initiator, 0, sizeof(s->shadow_initiator));
    memset(s->shadow_target, 0, sizeof(s->shadow_target));
    s->slave_status = LINKEDSEMI_SGPIO_MON_STATUS_RESET;
    s->slave_intr = 0;
    s->painted = 0;
    s->frame_seen = false;
    s->valid_frame = false;

    linkedsemi_sgpio_monitor_update_irq(s);
}

static int linkedsemi_sgpio_monitor_post_load(void *opaque, int version_id)
{
    LinkedsemiSGPIOMonitorState *s = LINKEDSEMI_SGPIO_MONITOR(opaque);

    linkedsemi_sgpio_monitor_update_irq(s);

    return 0;
}

static const VMStateDescription vmstate_linkedsemi_sgpio_monitor = {
    .name = TYPE_LINKEDSEMI_SGPIO_MONITOR,
    .version_id = 1,
    .minimum_version_id = 1,
    .post_load = linkedsemi_sgpio_monitor_post_load,
    .fields = (VMStateField[]) {
        VMSTATE_UINT32_ARRAY(initiator, LinkedsemiSGPIOMonitorState,
                             LINKEDSEMI_SGPIO_MON_WORDS),
        VMSTATE_UINT32_ARRAY(target, LinkedsemiSGPIOMonitorState,
                             LINKEDSEMI_SGPIO_MON_WORDS),
        VMSTATE_UINT32_ARRAY(shadow_initiator, LinkedsemiSGPIOMonitorState,
                             LINKEDSEMI_SGPIO_MON_WORDS),
        VMSTATE_UINT32_ARRAY(shadow_target, LinkedsemiSGPIOMonitorState,
                             LINKEDSEMI_SGPIO_MON_WORDS),
        VMSTATE_UINT32(slave_status, LinkedsemiSGPIOMonitorState),
        VMSTATE_UINT32(slave_intr, LinkedsemiSGPIOMonitorState),
        VMSTATE_UINT8(painted, LinkedsemiSGPIOMonitorState),
        VMSTATE_BOOL(frame_seen, LinkedsemiSGPIOMonitorState),
        VMSTATE_BOOL(valid_frame, LinkedsemiSGPIOMonitorState),
        VMSTATE_END_OF_LIST()
    },
};

static Property linkedsemi_sgpio_monitor_properties[] = {
    DEFINE_PROP_UINT8("device-id", LinkedsemiSGPIOMonitorState, device_id, 0),
    DEFINE_PROP_END_OF_LIST(),
};

static void linkedsemi_sgpio_monitor_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX SGPIO Monitor";
    dc->realize = linkedsemi_sgpio_monitor_realize;
    dc->reset = linkedsemi_sgpio_monitor_reset;
    dc->vmsd = &vmstate_linkedsemi_sgpio_monitor;
    device_class_set_props(dc, linkedsemi_sgpio_monitor_properties);
}

static const TypeInfo linkedsemi_sgpio_monitor_info = {
    .name          = TYPE_LINKEDSEMI_SGPIO_MONITOR,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedsemiSGPIOMonitorState),
    .class_init    = linkedsemi_sgpio_monitor_class_init,
};

static void linkedsemi_sgpio_monitor_register_types(void)
{
    type_register_static(&linkedsemi_sgpio_monitor_info);
}

type_init(linkedsemi_sgpio_monitor_register_types)

DeviceState *linkedsemi_sgpio_monitor_create(hwaddr addr, qemu_irq irq,
                                             unsigned device_id)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_SGPIO_MONITOR);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    qdev_prop_set_uint8(dev, "device-id", device_id);
    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}


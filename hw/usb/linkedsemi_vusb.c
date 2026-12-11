/*
 * Linkedsemi CMU910PIX Virtual_USB controller emulation.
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
#include "hw/usb/linkedsemi_vusb.h"
#include "hw/irq.h"

#include "trace.h"


/*
 * What is modelled
 * ----------------
 * The register mailbox of UM 3.36 (52 registers) plus the host-write record
 * FIFO and the single interrupt line.  No xHCI behaviour at all.
 *
 * The two sides of the window (CMU910PIX UM V0.6 §3.36):
 *   - 0x000-0x1ff is the only range the xHCI host can reach.  A read returns
 *     what the local CPU published; a write is a host register write and gets
 *     recorded into the FIFO so that the CPU can replay it (pwrite = 1).
 *   - 0x800 + N is the CPU write port: writing there makes the value visible at
 *     N (the manual describes every mirrored register as "Read data from
 *     address 0xNNN, 0x8NNN").
 *
 * Assumptions, all flagged in docs/system/riscv/cmu910-vusb.md:
 *   - a write in the low window never changes regs[]; it only records.
 *   - record_rdata1 holds the address in paddr[9:1] and the
 *     direction in bit 0, confirmed by chip designer.
 *   - reading recode_rdata0 consumes the head record, otherwise the FIFO could
 *     never drain; reading recode_rdata1 only peeks, because the ISR snapshots
 *     event_num before draining.
 *   - host reads are not recorded (there is no PCIe host in QEMU).
 *   - datain_intr_raw is set when a record arrives and either ram_intr_thres is
 *     0 or the FIFO already holds that many records.
 *   - datain_intr_clr only drops raw once the FIFO is empty, otherwise a record
 *     that arrives while the ISR runs would lose its interrupt.
 *   - s_time_count_en gates the micro-frame counter: while it is clear FRINDEX
 *     and MFINDEX hold their value instead of advancing.
 */

/* ==== helper function ==== */
static void linkedsemi_vusb_update_irq(LinkedSemiVusbState *s)
{
    bool data = s->datain_raw &&
                (s->fifo_ctrl &
                 R_LINKEDSEMI_VUSB_FIFO_CTRL_DATAIN_INTR_EN_MASK);
    bool overrun = s->overrun_raw &&
                   (s->fifo_ctrl &
                    R_LINKEDSEMI_VUSB_FIFO_CTRL_OVERRUN_ERR_INTR_EN_MASK);

    qemu_set_irq(s->irq, data || overrun);
}

static uint32_t linkedsemi_vusb_threshold(LinkedSemiVusbState *s)
{
    return FIELD_EX32(s->fifo_ctrl, LINKEDSEMI_VUSB_FIFO_CTRL, RAM_INTR_THRES);
}

/*
 * Fold the time elapsed since the last call into the micro-frame counter, but
 * only while s_time_count_en is set: clearing that bit freezes FRINDEX and
 * MFINDEX at their current value (UM V0.6 §3.36.2.44).
 */
static void linkedsemi_vusb_frame_sync(LinkedSemiVusbState *s)
{
    int64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);

    if (FIELD_EX32(s->fifo_ctrl, LINKEDSEMI_VUSB_FIFO_CTRL, TIME_COUNT_EN) &&
        now > s->frame_last_ns) {
        s->frame_ns += now - s->frame_last_ns;
    }
    s->frame_last_ns = now;
}

static void linkedsemi_vusb_record_pop(LinkedSemiVusbState *s)
{
    if (!s->rec_count) {
        return;
    }
    s->rec_head = (s->rec_head + 1) % LINKEDSEMI_VUSB_FIFO_DEPTH;
    s->rec_count--;
}

static void linkedsemi_vusb_record_push(LinkedSemiVusbState *s, uint32_t addr,
                                   uint32_t data)
{
    uint32_t thres = linkedsemi_vusb_threshold(s);

    if (s->rec_count == LINKEDSEMI_VUSB_FIFO_DEPTH) {
        s->overrun_raw = true;
        linkedsemi_vusb_update_irq(s);
        return;
    }

    s->rec[s->rec_tail].addr = addr;
    s->rec[s->rec_tail].data = data;
    s->rec[s->rec_tail].is_write = true;
    s->rec_tail = (s->rec_tail + 1) % LINKEDSEMI_VUSB_FIFO_DEPTH;
    s->rec_count++;

    if (thres == 0 || s->rec_count >= thres) {
        s->datain_raw = true;
    }

    linkedsemi_vusb_update_irq(s);
}

/* ==== MMIO ==== */
static uint32_t linkedsemi_vusb_fifo_ctrl_read(LinkedSemiVusbState *s)
{
    uint32_t val = s->fifo_ctrl;

    /* W1C */
    val = FIELD_DP32(val, LINKEDSEMI_VUSB_FIFO_CTRL, DATAIN_INTR_CLR, 0);
    val = FIELD_DP32(val, LINKEDSEMI_VUSB_FIFO_CTRL, OVERRUN_ERR_INTR_CLR, 0);
    val = FIELD_DP32(val, LINKEDSEMI_VUSB_FIFO_CTRL, COUNT_NUM_CLR, 0);

    val = FIELD_DP32(val, LINKEDSEMI_VUSB_FIFO_CTRL, DATAIN_INTR_RAW,
                     s->datain_raw ? 1 : 0);
    val = FIELD_DP32(val, LINKEDSEMI_VUSB_FIFO_CTRL, OVERRUN_ERR_INTR_RAW,
                     s->overrun_raw ? 1 : 0);
    val = FIELD_DP32(val, LINKEDSEMI_VUSB_FIFO_CTRL, RAM_DATA_INDEX,
                     s->rec_count);

    return val;
}

static uint32_t linkedsemi_vusb_record_rdata1_read(LinkedSemiVusbState *s)
{
    const LinkedSemiVusbRecord *rec;
    uint32_t val = 0;

    if (!s->rec_count) {
        return 0;
    }
    rec = &s->rec[s->rec_head];

    val = FIELD_DP32(val, LINKEDSEMI_VUSB_RECORD_RDATA1, PADDR, rec->addr);
    val = FIELD_DP32(val, LINKEDSEMI_VUSB_RECORD_RDATA1, PWRITE,
                     rec->is_write ? 1 : 0);

    return val;
}

static uint32_t linkedsemi_vusb_record_rdata0_read(LinkedSemiVusbState *s)
{
    uint32_t val = s->rec_count ? s->rec[s->rec_head].data : 0;
    linkedsemi_vusb_record_pop(s);
    return val;
}

static uint32_t linkedsemi_vusb_mfindex_read(LinkedSemiVusbState *s)
{
    linkedsemi_vusb_frame_sync(s);

    /* xHCI MFINDEX and EHCI FRINDEX bit range = [13:0] */
    return (uint32_t)((s->frame_ns / LINKEDSEMI_VUSB_MICROFRAME_NS) & 0x3fff);
}

/*
 * The vendor private block (fifo_ctrl, clkdiv, recode_rdata0/1) is the only
 * part of the window with behaviour of its own.  It lives at 0x200-0x20c, has
 * no mirror in the 0x800-0xfff CPU port, and the host side cannot reach it.
 */
static uint32_t linkedsemi_vusb_private_read(LinkedSemiVusbState *s,
                                             hwaddr reg)
{
    switch (reg) {
    case LINKEDSEMI_R_VUSB_FIFO_CTRL:
        return linkedsemi_vusb_fifo_ctrl_read(s);
    case LINKEDSEMI_R_VUSB_CLKDIV:
        return s->clkdiv;
    case LINKEDSEMI_R_VUSB_RECORD_RDATA1:
        return linkedsemi_vusb_record_rdata1_read(s);
    case LINKEDSEMI_R_VUSB_RECORD_RDATA0:
        return linkedsemi_vusb_record_rdata0_read(s);
    default:
        g_assert_not_reached();
    }
}

/*
 * Naming shared by linkedsemi_vusb_read() and linkedsemi_vusb_write():
 *   offset  the raw MMIO offset, 0x000-0xfff
 *   mirror  the access came through the 0x800-0xfff CPU port
 *   reg     the register offset with the CPU port folded away (offset & 0x7ff),
 *           so that 0xNNN and 0x8NNN decode to the same case
 */
static uint64_t linkedsemi_vusb_read(void *opaque, hwaddr offset,
                                     unsigned size)
{
    LinkedSemiVusbState *s = LINKEDSEMI_VUSB(opaque);
    bool mirror = offset >= LINKEDSEMI_VUSB_MIRROR_BASE;
    hwaddr reg = offset & (LINKEDSEMI_VUSB_MIRROR_BASE - 1);
    uint32_t value;

    if (offset >= LINKEDSEMI_VUSB_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds read at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return 0;
    }

    switch (reg) {
    case LINKEDSEMI_R_VUSB_FIFO_CTRL:
    case LINKEDSEMI_R_VUSB_CLKDIV:
    case LINKEDSEMI_R_VUSB_RECORD_RDATA1:
    case LINKEDSEMI_R_VUSB_RECORD_RDATA0:
        /* the vendor private registers exist once, at their own offset */
        if (mirror) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: no mirror for 0x%03" HWADDR_PRIx
                          " (read at 0x%04" HWADDR_PRIx ")\n",
                          __func__, reg, offset);
            value = 0;
            break;
        }
        value = linkedsemi_vusb_private_read(s, reg);
        break;
    case LINKEDSEMI_R_VUSB_DOORBELL(0) ...
         LINKEDSEMI_R_VUSB_DOORBELL(LINKEDSEMI_VUSB_NR_DOORBELLS - 1):
        /* Doorbells: write only */
        value = 0;
        break;
    case LINKEDSEMI_R_VUSB_FRINDEX:
    case LINKEDSEMI_R_VUSB_MFINDEX:
        value = linkedsemi_vusb_mfindex_read(s);
        break;
    default:
        value = s->regs[reg >> 2];
        break;
    }

    trace_linkedsemi_vusb_read(offset, value);
    return value;
}

static void linkedsemi_vusb_fifo_ctrl_write(LinkedSemiVusbState *s,
                                            uint32_t value)
{
    uint32_t rw_mask = (R_LINKEDSEMI_VUSB_FIFO_CTRL_READ_DATA_IN_SEL_MASK |
                        R_LINKEDSEMI_VUSB_FIFO_CTRL_DATAIN_INTR_EN_MASK |
                        R_LINKEDSEMI_VUSB_FIFO_CTRL_OVERRUN_ERR_INTR_EN_MASK |
                        R_LINKEDSEMI_VUSB_FIFO_CTRL_TIME_COUNT_EN_MASK |
                        R_LINKEDSEMI_VUSB_FIFO_CTRL_RAM_INTR_THRES_MASK);

    /*
     * Fold the time counted under the current s_time_count_en before it
     * changes: clearing the bit then freezes FRINDEX / MFINDEX where they are,
     * and setting it again does not make them jump.
     */
    linkedsemi_vusb_frame_sync(s);

    /* only update rw regs */
    s->fifo_ctrl = value & rw_mask;

    if (FIELD_EX32(value, LINKEDSEMI_VUSB_FIFO_CTRL, DATAIN_INTR_CLR)) {
        /* when write DATAIN_INTR_CLR, another record may come in */
        s->datain_raw = (s->rec_count != 0);
    }
    if (FIELD_EX32(value, LINKEDSEMI_VUSB_FIFO_CTRL, OVERRUN_ERR_INTR_CLR)) {
        s->overrun_raw = false;
    }
    if (FIELD_EX32(value, LINKEDSEMI_VUSB_FIFO_CTRL, COUNT_NUM_CLR)) {
        /* clears the micro-frame counter behind FRINDEX / MFINDEX */
        s->frame_ns = 0;
    }

    linkedsemi_vusb_update_irq(s);
}

/*
 * A host register write: recorded for the CPU to replay.  The host side cannot
 * reach anything at or above 0x200, so a record address always fits in
 * paddr[9:1].
 */
static void linkedsemi_vusb_host_write(LinkedSemiVusbState *s, hwaddr offset,
                                       uint32_t value)
{
    if (offset >= LINKEDSEMI_VUSB_HOST_WINDOW_END) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: host write outside the 0x000-0x1ff window at "
                      "0x%04" HWADDR_PRIx "\n", __func__, offset);
        return;
    }

    linkedsemi_vusb_record_push(s, offset, value);
}

static void linkedsemi_vusb_private_write(LinkedSemiVusbState *s, hwaddr reg,
                                          uint32_t value)
{
    switch (reg) {
    case LINKEDSEMI_R_VUSB_FIFO_CTRL:
        linkedsemi_vusb_fifo_ctrl_write(s, value);
        break;
    case LINKEDSEMI_R_VUSB_CLKDIV:
        s->clkdiv = value;
        break;
    case LINKEDSEMI_R_VUSB_RECORD_RDATA1:
    case LINKEDSEMI_R_VUSB_RECORD_RDATA0:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to read-only register at 0x%04"
                      HWADDR_PRIx "\n", __func__, reg);
        break;
    default:
        g_assert_not_reached();
    }
}

static void linkedsemi_vusb_write(void *opaque, hwaddr offset,
                                  uint64_t value, unsigned size)
{
    LinkedSemiVusbState *s = LINKEDSEMI_VUSB(opaque);
    bool mirror = offset >= LINKEDSEMI_VUSB_MIRROR_BASE;
    hwaddr reg = offset & (LINKEDSEMI_VUSB_MIRROR_BASE - 1);

    if (offset >= LINKEDSEMI_VUSB_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: out-of-bounds write at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return;
    }

    trace_linkedsemi_vusb_write(offset, value);

    switch (reg) {
    case LINKEDSEMI_R_VUSB_FIFO_CTRL:
    case LINKEDSEMI_R_VUSB_CLKDIV:
    case LINKEDSEMI_R_VUSB_RECORD_RDATA1:
    case LINKEDSEMI_R_VUSB_RECORD_RDATA0:
        /* the vendor private registers exist once, at their own offset */
        if (mirror) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: no mirror for 0x%03" HWADDR_PRIx
                          " (write at 0x%04" HWADDR_PRIx ")\n",
                          __func__, reg, offset);
            break;
        }
        linkedsemi_vusb_private_write(s, reg, value);
        break;
    case LINKEDSEMI_R_VUSB_FRINDEX:
    case LINKEDSEMI_R_VUSB_MFINDEX:
        qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: read only regs 0x%03" HWADDR_PRIx
                          " (write at 0x%04" HWADDR_PRIx ")\n",
                          __func__, reg, offset);
        break;
    case LINKEDSEMI_R_VUSB_PORTSC:
    case LINKEDSEMI_R_VUSB_PORTPMSC:
    case LINKEDSEMI_R_VUSB_PORTLI:
    case LINKEDSEMI_R_VUSB_PORTLPMC:
    case LINKEDSEMI_R_VUSB_PORT_DOORBELL:
        /*
         * vHub port block, CMU910 UM V0.6 §3.36.2.48-3.36.2.52.
         *
         * The CPU publishes these at 0xc80 + N and the host reads them back at
         * 0x480 + N, but the host has no write path: a record address is only
         * paddr[8:0], which cannot encode 0x480.  So the block is written
         * through the publish window only and a write at the plain offset is
         * dropped.
         */
        if (!mirror) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: vHub port register 0x%03" HWADDR_PRIx
                          " is host read only, publish through 0x%03"
                          HWADDR_PRIx "\n", __func__, reg,
                          reg | LINKEDSEMI_VUSB_MIRROR_BASE);
            break;
        }
        s->regs[reg >> 2] = value;
        break;
    default:
        if (mirror) {
            /*
             * The CPU publishes the value the host will read back from the
             * same register.  regs[] is plain storage; no register in it has
             * behaviour of its own, because the guest engine keeps the shadows
             * and writes them back whole.
             */
            s->regs[reg >> 2] = value;
        } else {
            linkedsemi_vusb_host_write(s, offset, value);
        }
        break;
    }
}

static const MemoryRegionOps linkedsemi_vusb_ops = {
    .read = linkedsemi_vusb_read,
    .write = linkedsemi_vusb_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/*
 * Map one Virtual_USB register window at @addr and wire its single interrupt
 * line to @irq.
 */
DeviceState *linkedsemi_vusb_create(hwaddr addr, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_VUSB);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

/* ==== QOM ==== */
static const VMStateDescription vmstate_linkedsemi_vusb_record = {
    .name = "linkedsemi-vusb-record",
    .version_id = 0,
    .minimum_version_id = 0,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32(addr, LinkedSemiVusbRecord),
        VMSTATE_UINT32(data, LinkedSemiVusbRecord),
        VMSTATE_BOOL(is_write, LinkedSemiVusbRecord),
        VMSTATE_END_OF_LIST()
    },
};

static const VMStateDescription vmstate_linkedsemi_vusb = {
    .name = TYPE_LINKEDSEMI_VUSB,
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32_ARRAY(regs, LinkedSemiVusbState,
                             LINKEDSEMI_VUSB_MIRROR_WORDS),
        VMSTATE_UINT32(fifo_ctrl, LinkedSemiVusbState),
        VMSTATE_BOOL(datain_raw, LinkedSemiVusbState),
        VMSTATE_BOOL(overrun_raw, LinkedSemiVusbState),
        VMSTATE_UINT32(clkdiv, LinkedSemiVusbState),
        VMSTATE_STRUCT_ARRAY(rec, LinkedSemiVusbState,
                             LINKEDSEMI_VUSB_FIFO_DEPTH, 0,
                             vmstate_linkedsemi_vusb_record,
                             LinkedSemiVusbRecord),
        VMSTATE_UINT32(rec_head, LinkedSemiVusbState),
        VMSTATE_UINT32(rec_tail, LinkedSemiVusbState),
        VMSTATE_UINT32(rec_count, LinkedSemiVusbState),
        /*
         * Micro-frame counter state.  frame_ns is relative, frame_last_ns is an
         * absolute QEMU_CLOCK_VIRTUAL stamp; migrating both keeps FRINDEX /
         * MFINDEX monotonic across a migration and lets the counter resume
         * from the same phase.  Nothing consumes the value, so the two hosts
         * need not agree on absolute time.
         */
        VMSTATE_INT64(frame_ns, LinkedSemiVusbState),
        VMSTATE_INT64(frame_last_ns, LinkedSemiVusbState),
        VMSTATE_END_OF_LIST()
    },
};

static void linkedsemi_vusb_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedSemiVusbState *s = LINKEDSEMI_VUSB(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_vusb_ops, s,
                          TYPE_LINKEDSEMI_VUSB, LINKEDSEMI_VUSB_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    s->frame_ns = 0;
    s->frame_last_ns = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
}

static void linkedsemi_vusb_reset(DeviceState *dev)
{
    LinkedSemiVusbState *s = LINKEDSEMI_VUSB(dev);

    memset(s->regs, 0, sizeof(s->regs));
    s->fifo_ctrl = 0;
    s->datain_raw = false;
    s->overrun_raw = false;
    s->clkdiv = 0;
    s->rec_head = 0;
    s->rec_tail = 0;
    s->rec_count = 0;
    s->frame_ns = 0;
    s->frame_last_ns = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);

    linkedsemi_vusb_update_irq(s);
}

static void linkedsemi_vusb_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX Virtual_USB controller";
    dc->realize = linkedsemi_vusb_realize;
    dc->reset = linkedsemi_vusb_reset;
    dc->vmsd = &vmstate_linkedsemi_vusb;
}

static const TypeInfo linkedsemi_vusb_info = {
    .name          = TYPE_LINKEDSEMI_VUSB,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedSemiVusbState),
    .class_init    = linkedsemi_vusb_class_init,
};

static void linkedsemi_vusb_register_types(void)
{
    type_register_static(&linkedsemi_vusb_info);
}

type_init(linkedsemi_vusb_register_types)

/*
 * Linkedsemi CMU910PIX SGPIO Master emulation.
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
#include "qapi/visitor.h"
#include "migration/vmstate.h"
#include "hw/gpio/linkedsemi_sgpio.h"
#include "hw/gpio/linkedsemi_sgpio_monitor.h"
#include "hw/irq.h"
#include "hw/qdev-properties.h"

/*
 * What is modelled
 * ----------------
 * All 73 registers of UM V0.6 §3.42 (8 groups x 7, CONFG, 8 MASK, 8
 * READ_DATA), the write-one-to-clear STATUS bits and the single level
 * sensitive interrupt line.
 *
 * Timing is not modelled: there is no CLK/DATA/CTRL waveform and no
 * 74LV165/74LV595 chain.  The register array is the whole contract a driver
 * relies on, which is the same granularity upstream QEMU uses for the Aspeed
 * serial GPIO controller.
 *
 * Pin model:
 *   - SGPIOx is the manual's "Write Port data out register, Read Port data in"
 *     (§3.42.2.1): a write replaces the output frame and drives the
 *     output lines, a read returns the last injected input frame.
 *   - the input frame is injected from outside through the uint32 QOM
 *     properties input0..input7 (one per group), because QEMU has no pin on
 *     this side of the 74LV165 chain.
 *
 * Assumptions, all flagged in docs/system/riscv/cmu910-sgpio.md:
 *   - a STATUS bit is only set while the matching INTR_EN bit is set; the
 *     vendor driver also ANDs status with enable, so either reading works.
 *   - level-low / level-high trigger modes are evaluated when the input frame
 *     changes, so a held level raises one interrupt instead of a storm.
 *   - INTR_TYPE0/1/2 form one three bit trigger code read at the same bit
 *     position of three registers (§3.42.2.3-2.5).
 *   - the clock gate (cpu0_sys_cfg_reg3 bit 25/26, §3.1.11.97 p.155) and the
 *     block reset (soft_sgpio_mst_wdt_rst_n, §3.1.11.196 p.192) live in the
 *     CRG, which QEMU does not model, so a device reset is the only reset.
 *   - MASK is described as "Unused" by the manual, so it is only stored.
 */

 enum {
    LS_SGPIO_TRIG_FALLING = 0,
    LS_SGPIO_TRIG_RISING,
    LS_SGPIO_TRIG_DUAL_EDGE,
    LS_SGPIO_TRIG_LEVEL_LOW,
    LS_SGPIO_TRIG_LEVEL_HIGH,
};

/* ==== helper function ==== */
static void linkedsemi_sgpio_update_irq(LinkedsemiSGPIOState *s)
{
    bool pending = false;
    unsigned g;

    for (g = 0; g < LINKEDSEMI_SGPIO_NR_GROUPS; g++) {
        pending |= ((s->irq_status[g] & s->intr_en[g]) != 0);
    }

    qemu_set_irq(s->irq, pending);
}

/*
 *      type2  type1 type0   trigger
 *        0     0     0      falling edge
 *        0     0     1      rising edge
 *        1     x     x      both edges
 *        0     1     0      level low
 *        0     1     1      level high
 */
static unsigned linkedsemi_sgpio_trigger(LinkedsemiSGPIOState *s, unsigned g,
                                         unsigned bit)
{
    if (extract32(s->int_type2[g], bit, 1)) {
        return LS_SGPIO_TRIG_DUAL_EDGE;
    }
    if (extract32(s->int_type1[g], bit, 1)) {
        return extract32(s->int_type0[g], bit, 1) ?
               LS_SGPIO_TRIG_LEVEL_HIGH : LS_SGPIO_TRIG_LEVEL_LOW;
    }
    return extract32(s->int_type0[g], bit, 1) ?
           LS_SGPIO_TRIG_RISING : LS_SGPIO_TRIG_FALLING;
}

static void linkedsemi_sgpio_set_outputs(LinkedsemiSGPIOState *s, unsigned g,
                                         uint32_t value)
{
    unsigned bit;

    for (bit = 0; bit < LINKEDSEMI_SGPIO_LANES_PER_GROUP; bit++) {
        qemu_set_irq(s->out_pins[g * LINKEDSEMI_SGPIO_LANES_PER_GROUP + bit],
                     extract32(value, bit, 1));
    }
}

static void linkedsemi_sgpio_input_update(LinkedsemiSGPIOState *s, unsigned g,
                                          uint32_t value)
{
    uint32_t prev = s->in_data[g];
    uint32_t changes = prev ^ value;
    uint32_t raised = 0;
    unsigned first1bit = 0;
    bool high = false;
    bool was_high = false;
    bool fire = false;

    s->in_data[g] = value;

    if (s->monitor) {
        linkedsemi_sgpio_monitor_observe_input(s->monitor, g, value);
    }

    while (changes) {
        first1bit = ctz32(changes);
        high = extract32(value, first1bit, 1);
        was_high = extract32(prev, first1bit, 1);

        switch (linkedsemi_sgpio_trigger(s, g, first1bit)) {
        case LS_SGPIO_TRIG_FALLING:
            fire = was_high && !high;
            break;
        case LS_SGPIO_TRIG_RISING:
            fire = !was_high && high;
            break;
        case LS_SGPIO_TRIG_DUAL_EDGE:
            fire = (was_high && !high) || (!was_high && high);
            break;
        case LS_SGPIO_TRIG_LEVEL_LOW:
            fire = !high;
            break;
        case LS_SGPIO_TRIG_LEVEL_HIGH:
            fire = high;
            break;
        default:
            /* won't fire under undefined trigger type */
            fire = false;
            break;
        }

        if (fire && extract32(s->intr_en[g], first1bit, 1)) {
            raised |= BIT(first1bit);
        }

        /* set bits below first1bit to zero */
        changes &= (changes - 1);
    }

    if (!raised) {
        return;
    }

    s->irq_status[g] |= raised;
    linkedsemi_sgpio_update_irq(s);
}

static void linkedsemi_sgpio_input_get(Object *obj, Visitor *v,
                                       const char *name, void *opaque,
                                       Error **errp)
{
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(obj);
    unsigned g = (uintptr_t)opaque;
    uint32_t value = s->in_data[g];

    visit_type_uint32(v, name, &value, errp);
}

static void linkedsemi_sgpio_input_set(Object *obj, Visitor *v,
                                       const char *name, void *opaque,
                                       Error **errp)
{
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(obj);
    unsigned g = (uintptr_t)opaque;
    uint32_t value;

    if (!visit_type_uint32(v, name, &value, errp)) {
        return;
    }

    linkedsemi_sgpio_input_update(s, g, value);
}

static void linkedsemi_sgpio_init(Object *obj)
{
    unsigned g;

    for (g = 0; g < LINKEDSEMI_SGPIO_NR_GROUPS; g++) {
        g_autofree char *name = g_strdup_printf("input%u", g);

        object_property_add(obj, name, "uint32",
                            linkedsemi_sgpio_input_get,
                            linkedsemi_sgpio_input_set, NULL,
                            (void *)(uintptr_t)g);
    }
}

/* ==== MMIO ==== */
static uint32_t linkedsemi_sgpio_group_read(LinkedsemiSGPIOState *s,
                                            hwaddr offset, unsigned size)
{
    unsigned g = offset / LINKEDSEMI_GROUP_STRIDE;
    hwaddr reg = offset % LINKEDSEMI_GROUP_STRIDE;

    switch (reg) {
    case LINKEDSEMI_R_SGPIO_DATA(0):
        /* read port data in (UM V0.6 §3.42.2.1, p.4875) */
        return s->in_data[g];
    case LINKEDSEMI_R_SGPIO_INTR_EN(0):
        return s->intr_en[g];
    case LINKEDSEMI_R_SGPIO_INTR_TYPE0(0):
        return s->int_type0[g];
    case LINKEDSEMI_R_SGPIO_INTR_TYPE1(0):
        return s->int_type1[g];
    case LINKEDSEMI_R_SGPIO_INTR_TYPE2(0):
        return s->int_type2[g];
    case LINKEDSEMI_R_SGPIO_STATUS(0):
        return s->irq_status[g];
    case LINKEDSEMI_R_SGPIO_REST_TOLERANT(0):
        return s->rest_tolerant[g];
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: unexpected group register read 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return 0;
    }
}

static void linkedsemi_sgpio_group_write(LinkedsemiSGPIOState *s,
                                            hwaddr offset, uint32_t value)
{
    unsigned g = offset / LINKEDSEMI_GROUP_STRIDE;
    hwaddr reg = offset % LINKEDSEMI_GROUP_STRIDE;

    switch (reg) {
    case LINKEDSEMI_R_SGPIO_DATA(0):
        s->out_data[g] = value;
        linkedsemi_sgpio_set_outputs(s, g, value);
        if (s->monitor) {
            linkedsemi_sgpio_monitor_observe_data(s->monitor, g, value);
        }
        break;
    case LINKEDSEMI_R_SGPIO_INTR_EN(0):
        s->intr_en[g] = value;
        linkedsemi_sgpio_update_irq(s);
        break;
    case LINKEDSEMI_R_SGPIO_INTR_TYPE0(0):
        s->int_type0[g] = value;
        break;
    case LINKEDSEMI_R_SGPIO_INTR_TYPE1(0):
        s->int_type1[g] = value;
        break;
    case LINKEDSEMI_R_SGPIO_INTR_TYPE2(0):
        s->int_type2[g] = value;
        break;
    case LINKEDSEMI_R_SGPIO_STATUS(0):
        /* W1C: one clears, zero keeps */
        s->irq_status[g] &= ~value;
        linkedsemi_sgpio_update_irq(s);
        break;
    case LINKEDSEMI_R_SGPIO_REST_TOLERANT(0):
        s->rest_tolerant[g] = value;
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: unexpected group register write 0x%04" HWADDR_PRIx
                      " (value 0x%08" PRIx32 ")\n", __func__, offset, value);
    }
}

static uint64_t linkedsemi_sgpio_read(void *opaque, hwaddr offset,
                                      unsigned size)
{
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(opaque);
    uint32_t value = 0;

    if (offset >= LINKEDSEMI_SGPIO_REG_END) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: read of undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return 0;
    }

    switch (offset) {
    case LINKEDSEMI_R_SGPIO_DATA(0) ...
         LINKEDSEMI_R_SGPIO_REST_TOLERANT(LINKEDSEMI_SGPIO_NR_GROUPS - 1):
        value = linkedsemi_sgpio_group_read(s, offset, size);
        break;
    case LINKEDSEMI_R_SGPIO_CONFG:
        value = s->config;
        break;
    case LINKEDSEMI_R_SGPIO_MASK(0) ...
         LINKEDSEMI_R_SGPIO_MASK(LINKEDSEMI_SGPIO_NR_GROUPS - 1):
        value = s->mask[(offset - LINKEDSEMI_R_SGPIO_MASK(0)) >> 2];
        break;
    case LINKEDSEMI_R_SGPIO_READ_DATA(0) ...
        LINKEDSEMI_R_SGPIO_READ_DATA(LINKEDSEMI_SGPIO_NR_GROUPS - 1):
        value = s->out_data[(offset - LINKEDSEMI_R_SGPIO_READ_DATA(0)) >> 2];
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                    "%s: read of undefined register at 0x%04" HWADDR_PRIx
                    " (size %u)\n", __func__, offset, size);
        return 0;
    }

    return value;
}

static void linkedsemi_sgpio_write(void *opaque, hwaddr offset, uint64_t data,
                                   unsigned size)
{
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(opaque);

    if (offset >= LINKEDSEMI_SGPIO_REG_END) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return;
    }

    switch (offset) {
    case LINKEDSEMI_R_SGPIO_DATA(0) ...
         LINKEDSEMI_R_SGPIO_REST_TOLERANT(LINKEDSEMI_SGPIO_NR_GROUPS - 1):
        linkedsemi_sgpio_group_write(s, offset, (uint32_t)data);
        break;
    case LINKEDSEMI_R_SGPIO_CONFG:
        if (data & ~LINKEDSEMI_SGPIO_CONFG_WMASK) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: config reserved bits [15:11] and [4:2] are "
                          "read only, dropping 0x%08" PRIx32 "\n", __func__,
                          (uint32_t)(data & ~LINKEDSEMI_SGPIO_CONFG_WMASK));
        }
        s->config = (uint32_t)data & LINKEDSEMI_SGPIO_CONFG_WMASK;
        break;
    case LINKEDSEMI_R_SGPIO_MASK(0) ...
         LINKEDSEMI_R_SGPIO_MASK(LINKEDSEMI_SGPIO_NR_GROUPS - 1):
        /* latched only, see linkedsemi_sgpio_read() */
        s->mask[(offset - LINKEDSEMI_R_SGPIO_MASK(0)) >> 2] = (uint32_t)data;
        break;
    case LINKEDSEMI_R_SGPIO_READ_DATA(0) ...
        LINKEDSEMI_R_SGPIO_READ_DATA(LINKEDSEMI_SGPIO_NR_GROUPS - 1):
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to read-only READ_DATA at 0x%04"
                      HWADDR_PRIx "\n", __func__, offset);
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return;
    }
}

static const MemoryRegionOps linkedsemi_sgpio_ops = {
    .read = linkedsemi_sgpio_read,
    .write = linkedsemi_sgpio_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/* ==== QOM ==== */
static void linkedsemi_sgpio_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_sgpio_ops, s,
                          TYPE_LINKEDSEMI_SGPIO, LINKEDSEMI_SGPIO_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);
    qdev_init_gpio_out(dev, s->out_pins, LINKEDSEMI_SGPIO_NR_PINS);
}

static void linkedsemi_sgpio_reset(DeviceState *dev)
{
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(dev);
    unsigned g;

    memset(s->out_data, 0, sizeof(s->out_data));
    memset(s->in_data, 0, sizeof(s->in_data));
    memset(s->intr_en, 0, sizeof(s->intr_en));
    memset(s->int_type0, 0, sizeof(s->int_type0));
    memset(s->int_type1, 0, sizeof(s->int_type1));
    memset(s->int_type2, 0, sizeof(s->int_type2));
    memset(s->irq_status, 0, sizeof(s->irq_status));
    memset(s->rest_tolerant, 0, sizeof(s->rest_tolerant));
    memset(s->mask, 0, sizeof(s->mask));
    s->config = 0;

    for (g = 0; g < LINKEDSEMI_SGPIO_NR_GROUPS; g++) {
        linkedsemi_sgpio_set_outputs(s, g, 0);
    }

    linkedsemi_sgpio_update_irq(s);
}

static int linkedsemi_sgpio_post_load(void *opaque, int version_id)
{
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(opaque);
    unsigned g;

    for (g = 0; g < LINKEDSEMI_SGPIO_NR_GROUPS; g++) {
        linkedsemi_sgpio_set_outputs(s, g, s->out_data[g]);
    }
    linkedsemi_sgpio_update_irq(s);

    return 0;
}

static const VMStateDescription vmstate_linkedsemi_sgpio = {
    .name = TYPE_LINKEDSEMI_SGPIO,
    .version_id = 1,
    .minimum_version_id = 1,
    .post_load = linkedsemi_sgpio_post_load,
    .fields = (VMStateField[]) {
        VMSTATE_UINT32_ARRAY(out_data, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(in_data, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(intr_en, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(int_type0, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(int_type1, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(int_type2, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(irq_status, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(rest_tolerant, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32_ARRAY(mask, LinkedsemiSGPIOState,
                             LINKEDSEMI_SGPIO_NR_GROUPS),
        VMSTATE_UINT32(config, LinkedsemiSGPIOState),
        VMSTATE_END_OF_LIST()
    },
};

static Property linkedsemi_sgpio_properties[] = {
    DEFINE_PROP_UINT8("device-id", LinkedsemiSGPIOState, device_id, 0),
    DEFINE_PROP_END_OF_LIST(),
};

static void linkedsemi_sgpio_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX SGPIO Master";
    dc->realize = linkedsemi_sgpio_realize;
    dc->reset = linkedsemi_sgpio_reset;
    dc->vmsd = &vmstate_linkedsemi_sgpio;
    device_class_set_props(dc, linkedsemi_sgpio_properties);
}

static const TypeInfo linkedsemi_sgpio_info = {
    .name          = TYPE_LINKEDSEMI_SGPIO,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedsemiSGPIOState),
    .instance_init = linkedsemi_sgpio_init,
    .class_init    = linkedsemi_sgpio_class_init,
};

static void linkedsemi_sgpio_register_types(void)
{
    type_register_static(&linkedsemi_sgpio_info);
}

type_init(linkedsemi_sgpio_register_types)

DeviceState *linkedsemi_sgpio_create(hwaddr addr, qemu_irq irq,
                                     unsigned device_id)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_SGPIO);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    qdev_prop_set_uint8(dev, "device-id", device_id);
    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

/*
 * Wire the on-SoC monitor that snoops this master.  The master only pushes
 * frame words to it, so there is no back pointer and no QOM reference cycle.
 */
void linkedsemi_sgpio_set_monitor(DeviceState *dev, DeviceState *monitor)
{
    LinkedsemiSGPIOState *s = LINKEDSEMI_SGPIO(dev);

    s->monitor = monitor ? LINKEDSEMI_SGPIO_MONITOR(monitor) : NULL;
}

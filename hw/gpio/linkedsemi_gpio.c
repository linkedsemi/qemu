/*
 * Linkedsemi GPIO controller emulation.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, see <http://www.gnu.org/licenses/>.
 */

#include "qemu/osdep.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "hw/irq.h"
#include "hw/qdev-properties.h"
#include "migration/vmstate.h"
#include "qapi/error.h"
#include "hw/gpio/linkedsemi_gpio.h"
#include "hw/gpio/linkedsemi_gpio_layouts.h"

/*
 * Each bank has 18 interrupt source registers.  The msk/clr/raw/stt block
 * bases are the R_GPAB_INTR0_* and R_GPAB_INTR1_* register offsets.
 */
#define LS_GPIO_NUM_INTR_REGS 18

static bool ls_gpio_read_reg_bit(LSGPIOState *s, uint16_t off, unsigned bit)
{
    if (off == NO_REG) {
        return false;
    }
    return (s->regs[off / 4] >> bit) & 1;
}

static bool ls_gpio_pin_func_slot_enabled(LSGPIOState *s, int n, int f)
{
    const LSGPIOLayout *l = &ls_gpio_layouts[n];

    if (f < 1 || f > 5 || l->func[f - 1].off == NO_REG) {
        return false;
    }
    return ls_gpio_read_reg_bit(s, l->func[f - 1].off, l->func[f - 1].bit);
}

static int ls_gpio_selected_func_slot(LSGPIOState *s, int n)
{
    int f;

    for (f = 1; f <= 5; f++) {
        if (ls_gpio_pin_func_slot_enabled(s, n, f)) {
            return f;
        }
    }
    return 0;
}

static bool ls_gpio_pin_is_gpio(LSGPIOState *s, int n)
{
    return ls_gpio_selected_func_slot(s, n) == ls_gpio_layouts[n].gpio_func;
}

static uint8_t ls_gpio_calc_pad_level(LSGPIOState *s, int n)
{
    const LSGPIOLayout *l = &ls_gpio_layouts[n];

    if (s->pins[n].ext_valid) {
        return s->pins[n].ext_level;
    }
    if (ls_gpio_read_reg_bit(s, l->pd.off, l->pd.bit)) {
        return 0;
    }
    if (ls_gpio_read_reg_bit(s, l->pu.off, l->pu.bit)) {
        return 1;
    }
    return 0;
}

static void ls_gpio_update_output_line(LSGPIOState *s, int n)
{
    const LSGPIOLayout *l = &ls_gpio_layouts[n];
    bool owns = ls_gpio_pin_is_gpio(s, n);
    bool oe = ls_gpio_read_reg_bit(s, l->oe.off, l->oe.bit);
    bool val = ls_gpio_read_reg_bit(s, l->o.off, l->o.bit);
    bool ode = l->ode.off != NO_REG &&
               ls_gpio_read_reg_bit(s, l->ode.off, l->ode.bit);
    bool out_val;

    /*
     * QEMU GPIO lines are binary, so there is no separate output-enable
     * line.  A pin that is not driven (not owned, OE=0, or open-drain
     * released) is represented by 0.
     */
    out_val = owns && oe && !ode && val;

    qemu_set_irq(s->gpio_out[n], out_val);
}

static void ls_gpio_update_pad(LSGPIOState *s, int n)
{
    const LSGPIOLayout *l = &ls_gpio_layouts[n];
    LSGPIOPinState *pin = &s->pins[n];
    uint8_t old_level = pin->pad_level;
    uint8_t new_level = ls_gpio_calc_pad_level(s, n);
    int bank;

    if (old_level != new_level) {
        unsigned edge = new_level ? 0 : 8;

        for (bank = 0; bank < 2; bank++) {
            const LSGPIORegBit *rb = &l->intr[bank][LS_INTR_RAW];

            s->regs[rb->off / 4] |= 1u << (rb->bit + edge);
        }
        pin->pad_level = new_level;
    }

    ls_gpio_update_output_line(s, n);
}

static void ls_gpio_update_stt(LSGPIOState *s, uint16_t msk_base,
                               uint16_t raw_base, uint16_t stt_base)
{
    int i;

    for (i = 0; i < LS_GPIO_NUM_INTR_REGS; i++) {
        s->regs[stt_base / 4 + i] =
            s->regs[raw_base / 4 + i] & ~s->regs[msk_base / 4 + i];
    }
}

static bool ls_gpio_read_stt_pending(LSGPIOState *s, uint16_t stt_base)
{
    int i;

    for (i = 0; i < LS_GPIO_NUM_INTR_REGS; i++) {
        if (s->regs[stt_base / 4 + i]) {
            return true;
        }
    }
    return false;
}

static void ls_gpio_update_irq(LSGPIOState *s)
{
    bool stt0, stt1;
    uint32_t sel;

    ls_gpio_update_stt(s, R_GPAB_INTR0_MSK, R_GPAB_INTR0_RAW,
                       R_GPAB_INTR0_STT);
    ls_gpio_update_stt(s, R_GPAB_INTR1_MSK, R_GPAB_INTR1_RAW,
                       R_GPAB_INTR1_STT);

    stt0 = ls_gpio_read_stt_pending(s, R_GPAB_INTR0_STT);
    stt1 = ls_gpio_read_stt_pending(s, R_GPAB_INTR1_STT);
    sel = s->regs[R_GPIO_INTR_SEL / 4] & 0x3;
    bool ext0 = ((sel & 0x1) == 0 && stt0) ||
                ((sel & 0x2) == 0 && stt1);
    bool ext1 = ((sel & 0x1) != 0 && stt0) ||
                ((sel & 0x2) != 0 && stt1);

    qemu_set_irq(s->ext0_irq, ext0);
    qemu_set_irq(s->ext1_irq, ext1);
}

static uint32_t ls_gpio_read_input_reg(LSGPIOState *s, hwaddr off)
{
    uint32_t v = 0;
    int n;

    for (n = 0; n < LS_GPIO_NUM_PADS; n++) {
        const LSGPIOLayout *l = &ls_gpio_layouts[n];

        if (l->i.off != off) {
            continue;
        }
        if (ls_gpio_read_reg_bit(s, l->ie.off, l->ie.bit)) {
            v |= (uint32_t)s->pins[n].pad_level << l->i.bit;
        }
    }

    return v;
}

static void ls_gpio_intr_clear(LSGPIOState *s, hwaddr off, uint16_t clr_base,
                          uint16_t raw_base, uint32_t value)
{
    int idx = (off - clr_base) / 4;

    s->regs[raw_base / 4 + idx] &= ~value;
    ls_gpio_update_irq(s);
}

static void ls_gpio_refresh_all(LSGPIOState *s)
{
    int n;

    for (n = 0; n < LS_GPIO_NUM_PADS; n++) {
        ls_gpio_update_pad(s, n);
    }
    ls_gpio_update_irq(s);
}

/* Find a register descriptor by offset (332 entries, linear scan is fine). */
static const LSGPIORegDesc *ls_gpio_find_reg_desc(hwaddr off)
{
    int i;

    for (i = 0; i < ARRAY_SIZE(ls_gpio_regs); i++) {
        if (ls_gpio_regs[i].offset == off) {
            return &ls_gpio_regs[i];
        }
    }
    return NULL;
}

static uint64_t ls_gpio_read(void *opaque, hwaddr off, unsigned size)
{
    LSGPIOState *s = opaque;
    const LSGPIORegDesc *d;

    if (size != 4 || (off & 3) || off >= LS_GPIO_MMIO_SIZE) {
        qemu_log_mask(LOG_UNIMP,
                      "%s: bad access off=0x%" HWADDR_PRIx " size=%u\n",
                      __func__, off, size);
        return 0;
    }

    d = ls_gpio_find_reg_desc(off);
    if (!d) {
        qemu_log_mask(LOG_UNIMP,
                      "%s: unimplemented off=0x%" HWADDR_PRIx "\n",
                      __func__, off);
        return 0;
    }
    switch (d->kind) {
    case LS_REG_INPUT:
        return ls_gpio_read_input_reg(s, off);
    case LS_REG_INTR_RAW0:
    case LS_REG_INTR_RAW1:
    case LS_REG_INTR_STT0:
    case LS_REG_INTR_STT1:
        return s->regs[off / 4];
    case LS_REG_INTR_CLR0:
    case LS_REG_INTR_CLR1:
        return 0;
    default:
        return s->regs[off / 4] & d->rmask;
    }
}

static void ls_gpio_write(void *opaque, hwaddr off, uint64_t value,
                          unsigned size)
{
    LSGPIOState *s = opaque;
    const LSGPIORegDesc *d;
    uint32_t old, new;

    if (size != 4 || (off & 3) || off >= LS_GPIO_MMIO_SIZE) {
        qemu_log_mask(LOG_UNIMP,
                      "%s: bad access off=0x%" HWADDR_PRIx " size=%u\n",
                      __func__, off, size);
        return;
    }

    d = ls_gpio_find_reg_desc(off);
    if (!d) {
        qemu_log_mask(LOG_UNIMP,
                      "%s: unimplemented off=0x%" HWADDR_PRIx "\n",
                      __func__, off);
        return;
    }
    if (d->kind == LS_REG_INTR_CLR0) {
        ls_gpio_intr_clear(s, off, R_GPAB_INTR0_CLR, R_GPAB_INTR0_RAW, value);
        return;
    }
    if (d->kind == LS_REG_INTR_CLR1) {
        ls_gpio_intr_clear(s, off, R_GPAB_INTR1_CLR, R_GPAB_INTR1_RAW, value);
        return;
    }

    old = s->regs[off / 4];
    new = (old & ~d->wmask) | ((uint32_t)value & d->wmask);
    s->regs[off / 4] = new;

    if (d->kind == LS_REG_INTR_MSK0 || d->kind == LS_REG_INTR_MSK1 ||
        d->kind == LS_REG_INTR_SEL) {
        ls_gpio_update_irq(s);
        return;
    }

    /*
     * Storage writes may change output values, output enables, pull
     * configuration or function selection.  Recompute all derived pin state;
     * 254 pins is small enough that this is not worth optimising yet.
     */
    ls_gpio_refresh_all(s);
}

static void ls_gpio_reset(DeviceState *dev)
{
    LSGPIOState *s = LINKEDSEMI_GPIO(dev);
    int n;

    memset(s->regs, 0, sizeof(s->regs));
    memset(s->pins, 0, sizeof(s->pins));

    s->regs[R_FUNC3_UVWX_EN / 4] = 0x00c00000;
    s->regs[R_GPJTAGMS_IE / 4] = 0x0000001f;

    for (n = 0; n < LS_GPIO_NUM_PADS; n++) {
        s->pins[n].pad_level = ls_gpio_calc_pad_level(s, n);
    }
    for (n = 0; n < LS_GPIO_NUM_PADS; n++) {
        ls_gpio_update_output_line(s, n);
    }
    ls_gpio_update_irq(s);
}

static void ls_gpio_input_handler(void *opaque, int n, int level)
{
    LSGPIOState *s = opaque;

    /*
     * A negative level means the external model is not driving the pin
     * (high-Z); 0 and 1 mean driven low/high.
     */
    s->pins[n].ext_valid = level >= 0;
    if (level >= 0) {
        s->pins[n].ext_level = level != 0;
    }
    ls_gpio_update_pad(s, n);
    ls_gpio_update_irq(s);
}

static const MemoryRegionOps ls_gpio_ops = {
    .read = ls_gpio_read,
    .write = ls_gpio_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 4,
    .valid.max_access_size = 4,
    .impl.min_access_size = 4,
    .impl.max_access_size = 4,
};

static void ls_gpio_realize(DeviceState *dev, Error **errp)
{
    LSGPIOState *s = LINKEDSEMI_GPIO(dev);

    memory_region_init_io(&s->iomem, OBJECT(dev), &ls_gpio_ops, s,
                          TYPE_LINKEDSEMI_GPIO, LS_GPIO_MMIO_SIZE);
    sysbus_init_mmio(SYS_BUS_DEVICE(dev), &s->iomem);

    sysbus_init_irq(SYS_BUS_DEVICE(dev), &s->ext0_irq);
    sysbus_init_irq(SYS_BUS_DEVICE(dev), &s->ext1_irq);

    qdev_init_gpio_in_named(dev, ls_gpio_input_handler, "gpio-in",
                            LS_GPIO_NUM_PADS);
    qdev_init_gpio_out_named(dev, s->gpio_out, "gpio-out",
                             LS_GPIO_NUM_PADS);
}

static int ls_gpio_post_load(void *opaque, int version_id)
{
    LSGPIOState *s = opaque;
    int n;

    /*
     * Register and pin state are migrated, but the qdev GPIO output lines
     * and the interrupt lines are not.  Recompute them.
     */
    for (n = 0; n < LS_GPIO_NUM_PADS; n++) {
        ls_gpio_update_output_line(s, n);
    }
    ls_gpio_update_irq(s);
    return 0;
}

static const VMStateDescription vmstate_lsgpio_pin = {
    .name = "ls-gpio-pin",
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT8(ext_level, LSGPIOPinState),
        VMSTATE_UINT8(ext_valid, LSGPIOPinState),
        VMSTATE_UINT8(pad_level, LSGPIOPinState),
        VMSTATE_END_OF_LIST()
    },
};

static const VMStateDescription vmstate_linkedsemi_gpio = {
    .name = TYPE_LINKEDSEMI_GPIO,
    .version_id = 1,
    .minimum_version_id = 1,
    .post_load = ls_gpio_post_load,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32_ARRAY(regs, LSGPIOState, LS_GPIO_NUM_REGS),
        VMSTATE_STRUCT_ARRAY(pins, LSGPIOState, LS_GPIO_NUM_PADS, 0,
                             vmstate_lsgpio_pin, LSGPIOPinState),
        VMSTATE_END_OF_LIST()
    },
};

static void ls_gpio_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = ls_gpio_realize;
    dc->reset = ls_gpio_reset;
    dc->vmsd = &vmstate_linkedsemi_gpio;
    dc->desc = "Linkedsemi GPIO controller";
    set_bit(DEVICE_CATEGORY_MISC, dc->categories);
}

static const TypeInfo ls_gpio_info = {
    .name = TYPE_LINKEDSEMI_GPIO,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LSGPIOState),
    .class_init = ls_gpio_class_init,
};

static void ls_gpio_register_types(void)
{
    type_register_static(&ls_gpio_info);
}

type_init(ls_gpio_register_types)

DeviceState *linkedsemi_gpio_create(hwaddr base, qemu_irq ext0,
                                    qemu_irq ext1)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_GPIO);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, base);
    if (ext0) {
        sysbus_connect_irq(sbd, 0, ext0);
    }
    if (ext1) {
        sysbus_connect_irq(sbd, 1, ext1);
    }
    return dev;
}

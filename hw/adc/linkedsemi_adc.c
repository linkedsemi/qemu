/*
 * Linkedsemi CMU910PIX ADC emulation.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One instance per ADC controller (adc0/1/2).
 */

#include "qemu/osdep.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qapi/error.h"
#include "hw/adc/linkedsemi_adc.h"
#include "hw/irq.h"
#include "hw/qdev-properties.h"
#include "migration/vmstate.h"
#include "trace.h"

/* Interrupt bits. */
#define LS_ADC_INTR_AWDL    (1u << 0)
#define LS_ADC_INTR_AWDH    (1u << 1)
#define LS_ADC_INTR_REG_END (1u << 2)
#define LS_ADC_INTR_INJ_END (1u << 3)
#define LS_ADC_INTR_FIF_END (1u << 4)
#define LS_ADC_INTR_FIF_OVR (1u << 5)
#define LS_ADC_INTR_REG_ERR (1u << 6)
#define LS_ADC_INTR_INJ_ERR (1u << 7)
#define LS_ADC_INTR_FIF_ERR (1u << 8)

static uint32_t *ls_adc_reg(LinkedSemiADCState *s, hwaddr offset)
{
    return &s->reg[offset >> 2];
}

static void ls_adc_update_irq(LinkedSemiADCState *s)
{
    uint32_t stat = (*ls_adc_reg(s, LINKEDSEMI_R_ADC_INTR_RAW) &
                     *ls_adc_reg(s, LINKEDSEMI_R_ADC_INTR_MSK)) &
                    LINKEDSEMI_ADC_INTR_BITS;

    qemu_set_irq(s->irq, stat != 0);
}

static void ls_adc_set_raw(LinkedSemiADCState *s, uint32_t bits)
{
    *ls_adc_reg(s, LINKEDSEMI_R_ADC_INTR_RAW) |=
        bits & LINKEDSEMI_ADC_INTR_BITS;
    ls_adc_update_irq(s);
}

/*
 * Apply the digital data path: injection offset, adc_res multiplier and
 * data_align.  AWD compares the raw 12-bit sample, not this value.
 */
static uint16_t ls_adc_format(LinkedSemiADCState *s, uint32_t raw,
                              uint32_t offset)
{
    uint32_t misc_ctrl = *ls_adc_reg(s, LINKEDSEMI_R_ADC_MISC_CTRL);
    uint32_t value = (raw & 0xfff) + offset;

    switch (FIELD_EX32(misc_ctrl, LINKEDSEMI_ADC_MISC_CTRL, ADC_RES)) {
    case 0:
        value *= 64;
        break;
    case 1:
        value *= 16;
        break;
    case 2:
        value *= 4;
        break;
    default:
        break;
    }
    value &= 0xffff;

    if (FIELD_EX32(misc_ctrl, LINKEDSEMI_ADC_MISC_CTRL, DATA_ALIGN)) {
        value = (value << 4) & 0xffff;
    }
    return value;
}

static void ls_adc_check_awd(LinkedSemiADCState *s, unsigned channel,
                             uint32_t raw, bool injection)
{
    uint32_t awd = *ls_adc_reg(s, LINKEDSEMI_R_ADC_AWD);
    uint32_t high = *ls_adc_reg(s, LINKEDSEMI_R_ADC_AWD_H) & 0xfff;
    uint32_t low = *ls_adc_reg(s, LINKEDSEMI_R_ADC_AWD_L) & 0xfff;
    bool enabled = injection ?
        FIELD_EX32(awd, LINKEDSEMI_ADC_AWD, INJ_AWDEN) :
        FIELD_EX32(awd, LINKEDSEMI_ADC_AWD, REG_AWDEN);

    if (!enabled) {
        return;
    }
    if (FIELD_EX32(awd, LINKEDSEMI_ADC_AWD, AWD_SINGLE) &&
        FIELD_EX32(awd, LINKEDSEMI_ADC_AWD, AWD_CHANNEL) != channel) {
        return;
    }
    if (raw > high) {
        ls_adc_set_raw(s, LS_ADC_INTR_AWDH);
    }
    if (raw < low) {
        ls_adc_set_raw(s, LS_ADC_INTR_AWDL);
    }
}

static unsigned ls_adc_reg_seq_channel(LinkedSemiADCState *s, unsigned rank)
{
    if (rank < 8) {
        return extract32(*ls_adc_reg(s, LINKEDSEMI_R_ADC_REG_CTRL0),
                         rank * 4, 4);
    }
    return extract32(*ls_adc_reg(s, LINKEDSEMI_R_ADC_REG_CTRL1),
                     (rank - 8) * 4, 4);
}

static void ls_adc_convert_regular(LinkedSemiADCState *s)
{
    unsigned len = FIELD_EX32(*ls_adc_reg(s, LINKEDSEMI_R_ADC_INJ_CTRL),
                              LINKEDSEMI_ADC_INJ_CTRL, REG_SEQLEN) + 1;
    unsigned rank;

    len = MIN(len, LINKEDSEMI_ADC_NUM_REG_DAT);
    trace_linkedsemi_adc_trigger("regular", len);

    for (rank = 0; rank < len; rank++) {
        unsigned channel = ls_adc_reg_seq_channel(s, rank);
        uint32_t raw = s->channel_value[channel] & 0xfff;

        ls_adc_check_awd(s, channel, raw, false);
        s->reg[(LINKEDSEMI_R_ADC_REG_DAT00 >> 2) + rank] =
            ls_adc_format(s, raw, 0);
    }
    ls_adc_set_raw(s, LS_ADC_INTR_REG_END);
}

static void ls_adc_convert_injection(LinkedSemiADCState *s)
{
    uint32_t inj_ctrl = *ls_adc_reg(s, LINKEDSEMI_R_ADC_INJ_CTRL);
    unsigned len = FIELD_EX32(inj_ctrl, LINKEDSEMI_ADC_INJ_CTRL,
                              INJ_SEQLEN) + 1;
    unsigned rank;

    len = MIN(len, LINKEDSEMI_ADC_NUM_INJ_DAT);
    trace_linkedsemi_adc_trigger("injection", len);

    for (rank = 0; rank < len; rank++) {
        unsigned channel = extract32(inj_ctrl, rank * 4, 4);
        uint32_t raw = s->channel_value[channel] & 0xfff;
        uint32_t offset = *ls_adc_reg(s, LINKEDSEMI_R_ADC_INJ_OFF00 + rank * 4)
                          & 0xfff;

        ls_adc_check_awd(s, channel, raw, true);
        s->reg[(LINKEDSEMI_R_ADC_INJ_DAT00 >> 2) + rank] =
            ls_adc_format(s, raw, offset);
    }
    ls_adc_set_raw(s, LS_ADC_INTR_INJ_END);
}

static void ls_adc_convert_loop(LinkedSemiADCState *s)
{
    unsigned len = FIELD_EX32(*ls_adc_reg(s, LINKEDSEMI_R_ADC_FIF_CTRL0),
                              LINKEDSEMI_ADC_FIF_CTRL0, FIF_SEQLEN) + 1;
    uint32_t fif_ctrl0 = *ls_adc_reg(s, LINKEDSEMI_R_ADC_FIF_CTRL0);
    unsigned rank;

    len = MIN(len, LINKEDSEMI_ADC_NUM_INJ_DAT);
    trace_linkedsemi_adc_trigger("loop", len);

    for (rank = 0; rank < len; rank++) {
        unsigned channel = extract32(fif_ctrl0, rank * 4, 4);
        uint16_t value = ls_adc_format(s, s->channel_value[channel] & 0xfff,
                                       0);

        if (s->fifo_count < LINKEDSEMI_ADC_FIFO_DEPTH) {
            s->fifo[s->fifo_count++] = value;
        } else {
            ls_adc_set_raw(s, LS_ADC_INTR_FIF_OVR);
        }
    }
    ls_adc_set_raw(s, LS_ADC_INTR_FIF_END);
}

static void ls_adc_trigger(LinkedSemiADCState *s, uint32_t value)
{
    uint32_t trig = value & 0x111;

    if (!trig) {
        return;
    }
    if (!FIELD_EX32(*ls_adc_reg(s, LINKEDSEMI_R_ADC_MISC_CTRL),
                    LINKEDSEMI_ADC_MISC_CTRL, ADC_EN)) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: trigger while ADC disabled\n", __func__);
        return;
    }

    if (trig & R_LINKEDSEMI_ADC_TRIG_REG_TRIG_MASK) {
        ls_adc_convert_regular(s);
    }
    if (trig & R_LINKEDSEMI_ADC_TRIG_INJ_TRIG_MASK) {
        ls_adc_convert_injection(s);
    }
    if (trig & R_LINKEDSEMI_ADC_TRIG_FIF_TRIG_MASK) {
        ls_adc_convert_loop(s);
    }
}

static uint32_t ls_adc_write_mask(hwaddr offset)
{
    switch (offset) {
    case LINKEDSEMI_R_ADC_ADCH:
        return 0xffff0100;
    case LINKEDSEMI_R_ADC_ADR:
        return 0x00ffffff;
    case LINKEDSEMI_R_ADC_AMIC_CTRL:
        return 0x0000ffff;
    case LINKEDSEMI_R_ADC_MISC:
        /* Misc layout: smpl_dly[31:20], trig_dly[19:12]. */
        return 0xfffff117;
    case LINKEDSEMI_R_ADC_AWD:
        return 0x0000111f;
    case LINKEDSEMI_R_ADC_AWD_H:
    case LINKEDSEMI_R_ADC_AWD_L:
    case LINKEDSEMI_R_ADC_INJ_OFF00:
    case LINKEDSEMI_R_ADC_INJ_OFF01:
    case LINKEDSEMI_R_ADC_INJ_OFF02:
    case LINKEDSEMI_R_ADC_INJ_OFF03:
        return 0x00000fff;
    case LINKEDSEMI_R_ADC_FIF_CTRL0:
        return 0x0003ffff;
    case LINKEDSEMI_R_ADC_INJ_CTRL:
        return 0x00f3ffff;
    case LINKEDSEMI_R_ADC_RSI_CTRL:
        return 0x000000f1;
    case LINKEDSEMI_R_ADC_FIF_CTRL1:
        return 0x0000ffff;
    case LINKEDSEMI_R_ADC_DISC_CTRL:
        return 0x00000f11;
    case LINKEDSEMI_R_ADC_MISC_CTRL:
        return 0x01ff7137;
    case LINKEDSEMI_R_ADC_INTR_MSK:
        return LINKEDSEMI_ADC_INTR_BITS;
    case LINKEDSEMI_R_ADC_TSMP:
    case LINKEDSEMI_R_ADC_REG_CTRL0:
    case LINKEDSEMI_R_ADC_REG_CTRL1:
    case LINKEDSEMI_R_ADC_CLK_CFG:
    case LINKEDSEMI_R_ADC_BYP_CFG:
    case LINKEDSEMI_R_ADC_CH_CFG:
        return 0xffffffff;
    default:
        return 0;
    }
}

static uint64_t ls_adc_read(void *opaque, hwaddr offset, unsigned size)
{
    LinkedSemiADCState *s = opaque;
    uint64_t value = 0;

    if ((offset & 3) || offset >= LINKEDSEMI_R_ADC_STAT + 4) {
        trace_linkedsemi_adc_read(offset, 0);
        return 0;
    }

    if (offset < LINKEDSEMI_ADC_MMIO_SIZE) {
        switch (offset) {
        case LINKEDSEMI_R_ADC_TRIG:
            /* Trigger bits are pulses and always read back as zero. */
            break;
        case LINKEDSEMI_R_ADC_INTR_CLR:
            break;
        case LINKEDSEMI_R_ADC_INTR_STAT:
            value = (*ls_adc_reg(s, LINKEDSEMI_R_ADC_INTR_RAW) &
                     *ls_adc_reg(s, LINKEDSEMI_R_ADC_INTR_MSK)) &
                    LINKEDSEMI_ADC_INTR_BITS;
            break;
        case LINKEDSEMI_R_ADC_INTR_RAW:
            value = *ls_adc_reg(s, LINKEDSEMI_R_ADC_INTR_RAW) &
                    LINKEDSEMI_ADC_INTR_BITS;
            break;
        case LINKEDSEMI_R_ADC_FIF_DAT:
            if (s->fifo_count) {
                value = s->fifo[0];
                s->fifo_count--;
                memmove(&s->fifo[0], &s->fifo[1],
                        s->fifo_count * sizeof(s->fifo[0]));
            }
            break;
        case LINKEDSEMI_R_ADC_FIFO_FLVL:
            value = s->fifo_count;
            break;
        case LINKEDSEMI_R_ADC_STAT:
            /* No externally visible FSM state in an instant conversion. */
            break;
        default:
            value = *ls_adc_reg(s, offset);
            break;
        }
    }

    trace_linkedsemi_adc_read(offset, value);
    return value;
}

static void ls_adc_write(void *opaque, hwaddr offset, uint64_t value,
                         unsigned size)
{
    LinkedSemiADCState *s = opaque;

    trace_linkedsemi_adc_write(offset, value);

    if ((offset & 3) || offset >= LINKEDSEMI_R_ADC_STAT + 4) {
        return;
    }

    switch (offset) {
    case LINKEDSEMI_R_ADC_TRIG:
        ls_adc_trigger(s, value);
        return;
    case LINKEDSEMI_R_ADC_INTR_CLR:
        *ls_adc_reg(s, LINKEDSEMI_R_ADC_INTR_RAW) &=
            ~((uint32_t)value & LINKEDSEMI_ADC_INTR_BITS);
        ls_adc_update_irq(s);
        return;
    case LINKEDSEMI_R_ADC_INTR_MSK:
        *ls_adc_reg(s, offset) = value & LINKEDSEMI_ADC_INTR_BITS;
        ls_adc_update_irq(s);
        return;
    case LINKEDSEMI_R_ADC_FIF_CTRL0:
        if (value & R_LINKEDSEMI_ADC_FIF_CTRL0_FIFO_CLR_MASK) {
            s->fifo_count = 0;
        }
        *ls_adc_reg(s, offset) =
            value & ls_adc_write_mask(offset);
        return;
    case LINKEDSEMI_R_ADC_INTR_STAT:
    case LINKEDSEMI_R_ADC_INTR_RAW:
    case LINKEDSEMI_R_ADC_FIF_DAT:
    case LINKEDSEMI_R_ADC_FIFO_FLVL:
    case LINKEDSEMI_R_ADC_STAT:
        return;
    default:
        if (offset >= LINKEDSEMI_R_ADC_REG_DAT00 &&
            offset < LINKEDSEMI_R_ADC_INJ_DAT00) {
            return;     /* REG_DAT00..15 are read-only */
        }
        if (offset >= LINKEDSEMI_R_ADC_INJ_DAT00 &&
            offset < LINKEDSEMI_R_ADC_FIF_DAT) {
            return;     /* INJ_DAT00..03 are read-only */
        }
        *ls_adc_reg(s, offset) = value & ls_adc_write_mask(offset);
        return;
    }
}

static const MemoryRegionOps ls_adc_ops = {
    .read = ls_adc_read,
    .write = ls_adc_write,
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

static void ls_adc_reset(DeviceState *dev)
{
    LinkedSemiADCState *s = LINKEDSEMI_ADC(dev);

    memset(s->reg, 0, sizeof(s->reg));
    s->reg[LINKEDSEMI_R_ADC_ADCH >> 2] = 0x80000000;
    s->reg[LINKEDSEMI_R_ADC_ADR >> 2] = 0x0090a1c0;
    s->reg[LINKEDSEMI_R_ADC_AMIC_CTRL >> 2] = 0x0000023e;
    s->reg[LINKEDSEMI_R_ADC_AWD_H >> 2] = 0x00000fff;
    /* misc_ctrl.adc_res resets to 3 (x1). */
    s->reg[LINKEDSEMI_R_ADC_MISC_CTRL >> 2] = 0x00000030;

    s->fifo_count = 0;
    qemu_set_irq(s->irq, 0);
}

static const VMStateDescription vmstate_linkedsemi_adc = {
    .name = TYPE_LINKEDSEMI_ADC,
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32_ARRAY(reg, LinkedSemiADCState,
                             LINKEDSEMI_ADC_NR_REGS),
        VMSTATE_UINT16_ARRAY(fifo, LinkedSemiADCState,
                             LINKEDSEMI_ADC_FIFO_DEPTH),
        VMSTATE_UINT32(fifo_count, LinkedSemiADCState),
        VMSTATE_UINT32_ARRAY(channel_value, LinkedSemiADCState,
                             LINKEDSEMI_ADC_NUM_CHANNELS),
        VMSTATE_END_OF_LIST()
    },
};

static Property linkedsemi_adc_properties[] = {
    DEFINE_PROP_UINT32("channel0", LinkedSemiADCState, channel_value[0],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel1", LinkedSemiADCState, channel_value[1],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel2", LinkedSemiADCState, channel_value[2],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel3", LinkedSemiADCState, channel_value[3],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel4", LinkedSemiADCState, channel_value[4],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel5", LinkedSemiADCState, channel_value[5],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel6", LinkedSemiADCState, channel_value[6],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel7", LinkedSemiADCState, channel_value[7],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel8", LinkedSemiADCState, channel_value[8],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel9", LinkedSemiADCState, channel_value[9],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel10", LinkedSemiADCState, channel_value[10],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel11", LinkedSemiADCState, channel_value[11],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel12", LinkedSemiADCState, channel_value[12],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel13", LinkedSemiADCState, channel_value[13],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel14", LinkedSemiADCState, channel_value[14],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_UINT32("channel15", LinkedSemiADCState, channel_value[15],
                       LINKEDSEMI_ADC_DEFAULT_SAMPLE),
    DEFINE_PROP_END_OF_LIST(),
};

static void ls_adc_realize(DeviceState *dev, Error **errp)
{
    LinkedSemiADCState *s = LINKEDSEMI_ADC(dev);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &ls_adc_ops, s,
                          TYPE_LINKEDSEMI_ADC, LINKEDSEMI_ADC_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);
}

static void ls_adc_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = ls_adc_realize;
    dc->reset = ls_adc_reset;
    dc->vmsd = &vmstate_linkedsemi_adc;
    device_class_set_props(dc, linkedsemi_adc_properties);
}

static const TypeInfo ls_adc_info = {
    .name = TYPE_LINKEDSEMI_ADC,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedSemiADCState),
    .class_init = ls_adc_class_init,
};

static void ls_adc_register_types(void)
{
    type_register_static(&ls_adc_info);
}

type_init(ls_adc_register_types)

DeviceState *linkedsemi_adc_create(hwaddr base, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_ADC);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, base);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

/*
 * Generic IEEE 1149.1 JTAG TAP target emulation.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The model is the peer on the far side of a JTAG master's TCK/TMS/TDI/TDO
 * pins.  One TCK cycle is processed synchronously: TMS/TDI are sampled,
 * the TAP state machine and the selected shift register advance, and the
 * TDO bit present during this cycle is returned.
 */

#include "qemu/osdep.h"
#include "qemu/bitops.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qapi/error.h"
#include "hw/misc/jtag_tap.h"
#include "hw/qdev-properties.h"
#include "migration/vmstate.h"
#include "trace.h"

static uint32_t jtag_tap_mask(uint32_t width)
{
    return width >= 32 ? 0xffffffffu : (1u << width) - 1;
}

/* TAP controller state transition table, indexed by TMS. */
static const uint8_t jtag_tap_next[JTAG_TAP_UPDATE_IR + 1][2] = {
    [JTAG_TAP_TLR]       = { JTAG_TAP_RTI,       JTAG_TAP_TLR },
    [JTAG_TAP_RTI]       = { JTAG_TAP_RTI,       JTAG_TAP_SELECT_DR },
    [JTAG_TAP_SELECT_DR] = { JTAG_TAP_CAPTURE_DR, JTAG_TAP_SELECT_IR },
    [JTAG_TAP_CAPTURE_DR] = { JTAG_TAP_SHIFT_DR,  JTAG_TAP_EXIT1_DR },
    [JTAG_TAP_SHIFT_DR]  = { JTAG_TAP_SHIFT_DR,  JTAG_TAP_EXIT1_DR },
    [JTAG_TAP_EXIT1_DR]  = { JTAG_TAP_PAUSE_DR,  JTAG_TAP_UPDATE_DR },
    [JTAG_TAP_PAUSE_DR]  = { JTAG_TAP_PAUSE_DR,  JTAG_TAP_EXIT2_DR },
    [JTAG_TAP_EXIT2_DR]  = { JTAG_TAP_SHIFT_DR,  JTAG_TAP_UPDATE_DR },
    [JTAG_TAP_UPDATE_DR] = { JTAG_TAP_RTI,       JTAG_TAP_SELECT_DR },
    [JTAG_TAP_SELECT_IR] = { JTAG_TAP_CAPTURE_IR, JTAG_TAP_TLR },
    [JTAG_TAP_CAPTURE_IR] = { JTAG_TAP_SHIFT_IR,  JTAG_TAP_EXIT1_IR },
    [JTAG_TAP_SHIFT_IR]  = { JTAG_TAP_SHIFT_IR,  JTAG_TAP_EXIT1_IR },
    [JTAG_TAP_EXIT1_IR]  = { JTAG_TAP_PAUSE_IR,  JTAG_TAP_UPDATE_IR },
    [JTAG_TAP_PAUSE_IR]  = { JTAG_TAP_PAUSE_IR,  JTAG_TAP_EXIT2_IR },
    [JTAG_TAP_EXIT2_IR]  = { JTAG_TAP_SHIFT_IR,  JTAG_TAP_UPDATE_IR },
    [JTAG_TAP_UPDATE_IR] = { JTAG_TAP_RTI,       JTAG_TAP_SELECT_DR },
};

static void jtag_tap_tap_reset(JtagTapState *s)
{
    s->state = JTAG_TAP_TLR;
    s->ir = s->idcode_ir & jtag_tap_mask(s->ir_width);
    s->ir_shift = 0;
    s->dr_shift = 0;
    s->dr_width = 1;
}

static void jtag_tap_reset(DeviceState *dev)
{
    JtagTapState *s = JTAG_TAP(dev);

    jtag_tap_tap_reset(s);
}

static uint32_t jtag_tap_ir_mask(JtagTapState *s)
{
    return jtag_tap_mask(s->ir_width);
}

static uint8_t jtag_tap_clock(Object *obj, bool tms, bool tdi)
{
    JtagTapState *s = JTAG_TAP(obj);
    uint8_t tdo = 0;

    /*
     * Parallel/shift actions are performed using the state held before this
     * TCK edge, then the TAP controller moves to the next state.
     */
    switch (s->state) {
    case JTAG_TAP_CAPTURE_DR:
        if (s->ir == (s->idcode_ir & jtag_tap_ir_mask(s))) {
            s->dr_width = 32;
            s->dr_shift = s->idcode;
        } else if (s->ir == (s->user_ir & jtag_tap_ir_mask(s))) {
            s->dr_width = s->user_dr_width;
            s->dr_shift = s->user_value & jtag_tap_mask(s->user_dr_width);
        } else {
            /*
             * BYPASS and every unknown instruction select the 1-bit bypass
             * register, which captures zero.
             */
            s->dr_width = 1;
            s->dr_shift = 0;
        }
        break;
    case JTAG_TAP_SHIFT_DR:
        tdo = s->dr_shift & 1;
        s->dr_shift >>= 1;
        s->dr_shift |= (uint32_t)(tdi & 1) << (s->dr_width - 1);
        break;
    case JTAG_TAP_UPDATE_DR:
        if (s->ir == (s->user_ir & jtag_tap_ir_mask(s))) {
            s->user_value = s->dr_shift & jtag_tap_mask(s->user_dr_width);
        }
        break;
    case JTAG_TAP_CAPTURE_IR:
        s->ir_shift = s->ir_capture & jtag_tap_ir_mask(s);
        break;
    case JTAG_TAP_SHIFT_IR:
        tdo = s->ir_shift & 1;
        s->ir_shift >>= 1;
        s->ir_shift |= (uint32_t)(tdi & 1) << (s->ir_width - 1);
        break;
    case JTAG_TAP_UPDATE_IR:
        s->ir = s->ir_shift & jtag_tap_ir_mask(s);
        break;
    case JTAG_TAP_TLR:
        /* Test-Logic-Reset selects IDCODE (or the configured reset opcode). */
        s->ir = s->idcode_ir & jtag_tap_ir_mask(s);
        break;
    default:
        break;
    }

    s->state = jtag_tap_next[s->state][tms ? 1 : 0];

    trace_jtag_tap_clock(s->state, tms, tdi, tdo);
    return tdo;
}

static void jtag_tap_set_trst(Object *obj, bool asserted)
{
    JtagTapState *s = JTAG_TAP(obj);

    trace_jtag_tap_trst(asserted);
    if (asserted) {
        jtag_tap_tap_reset(s);
    }
}

static void jtag_tap_realize(DeviceState *dev, Error **errp)
{
    JtagTapState *s = JTAG_TAP(dev);

    if (!s->ir_width || s->ir_width > JTAG_TAP_MAX_SHIFT_BITS) {
        error_setg(errp, "jtag-tap: ir-width must be 1..%u, got %u",
                   JTAG_TAP_MAX_SHIFT_BITS, s->ir_width);
        return;
    }
    if (!s->user_dr_width ||
        s->user_dr_width > JTAG_TAP_MAX_SHIFT_BITS) {
        error_setg(errp, "jtag-tap: user-dr-width must be 1..%u, got %u",
                   JTAG_TAP_MAX_SHIFT_BITS, s->user_dr_width);
        return;
    }
    if ((s->idcode_ir & jtag_tap_ir_mask(s)) ==
        (s->user_ir & jtag_tap_ir_mask(s))) {
        error_setg(errp, "jtag-tap: idcode-ir and user-ir must differ");
        return;
    }
    if (s->idcode_ir & ~jtag_tap_ir_mask(s)) {
        error_setg(errp, "jtag-tap: idcode-ir does not fit in ir-width");
        return;
    }
    if (s->user_ir & ~jtag_tap_ir_mask(s)) {
        error_setg(errp, "jtag-tap: user-ir does not fit in ir-width");
        return;
    }

    /* The TAP starts in Test-Logic-Reset with IDCODE selected. */
    jtag_tap_tap_reset(s);
}

static const VMStateDescription vmstate_jtag_tap = {
    .name = TYPE_JTAG_TAP,
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32(state, JtagTapState),
        VMSTATE_UINT32(ir, JtagTapState),
        VMSTATE_UINT32(ir_shift, JtagTapState),
        VMSTATE_UINT32(dr_shift, JtagTapState),
        VMSTATE_UINT32(dr_width, JtagTapState),
        VMSTATE_UINT32(user_value, JtagTapState),
        VMSTATE_END_OF_LIST()
    },
};

static Property jtag_tap_properties[] = {
    DEFINE_PROP_UINT32("idcode", JtagTapState, idcode,
                       JTAG_TAP_DEFAULT_IDCODE),
    DEFINE_PROP_UINT32("ir-width", JtagTapState, ir_width, 4),
    DEFINE_PROP_UINT32("ir-capture", JtagTapState, ir_capture, 0x1),
    DEFINE_PROP_UINT32("idcode-ir", JtagTapState, idcode_ir, 0x1),
    DEFINE_PROP_UINT32("user-ir", JtagTapState, user_ir, 0x2),
    DEFINE_PROP_UINT32("user-dr-width", JtagTapState, user_dr_width, 32),
    DEFINE_PROP_UINT32("user-value", JtagTapState, user_value, 0),
    DEFINE_PROP_END_OF_LIST(),
};

static void jtag_tap_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    JtagTargetClass *jtc = JTAG_TARGET_CLASS(klass);

    dc->realize = jtag_tap_realize;
    dc->reset = jtag_tap_reset;
    dc->vmsd = &vmstate_jtag_tap;
    dc->user_creatable = true;
    device_class_set_props(dc, jtag_tap_properties);

    jtc->clock = jtag_tap_clock;
    jtc->set_trst = jtag_tap_set_trst;
}

static const TypeInfo jtag_target_interface_info = {
    .name = TYPE_JTAG_TARGET,
    .parent = TYPE_INTERFACE,
    .class_size = sizeof(JtagTargetClass),
};

static const TypeInfo jtag_tap_info = {
    .name = TYPE_JTAG_TAP,
    .parent = TYPE_DEVICE,
    .instance_size = sizeof(JtagTapState),
    .class_init = jtag_tap_class_init,
    .interfaces = (InterfaceInfo[]) {
        { TYPE_JTAG_TARGET },
        { }
    },
};

static void jtag_tap_register_types(void)
{
    type_register_static(&jtag_target_interface_info);
    type_register_static(&jtag_tap_info);
}

type_init(jtag_tap_register_types)

/*
 * Generic IEEE 1149.1 JTAG TAP target emulation.
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_JTAG_TAP_H
#define HW_MISC_JTAG_TAP_H

#include "hw/qdev-core.h"
#include "qom/object.h"

/*
 * Interface implemented by a JTAG peer (the target on the other side of a
 * JTAG master's TCK/TMS/TDI/TDO pins).
 */
#define TYPE_JTAG_TARGET "jtag-target"
typedef struct JtagTargetClass JtagTargetClass;
DECLARE_CLASS_CHECKERS(JtagTargetClass, JTAG_TARGET, TYPE_JTAG_TARGET)

struct JtagTargetClass {
    InterfaceClass parent;

    /*
     * Advance the target by one TCK cycle with the given TMS/TDI values and
     * return the TDO bit sampled by the master for that cycle.
     */
    uint8_t (*clock)(Object *obj, bool tms, bool tdi);

    /*
     * Drive the target's TRST input.  asserted == true means TRST is low.
     */
    void (*set_trst)(Object *obj, bool asserted);
};

/*
 * A simple stand-alone IEEE 1149.1 TAP target: TAP state machine, IR/DR shift
 * registers, IDCODE, BYPASS and one configurable user data register.
 */
#define TYPE_JTAG_TAP "jtag-tap"
OBJECT_DECLARE_SIMPLE_TYPE(JtagTapState, JTAG_TAP)

/*
 * Synthetic IDCODE used when the "idcode" property is not overridden.  Bit 0
 * is set as required by IEEE 1149.1; "LSM" in the upper bytes is just a
 * marker.
 */
#define JTAG_TAP_DEFAULT_IDCODE     0x4c534d01
#define JTAG_TAP_MAX_SHIFT_BITS     32

typedef enum JtagTapFsmState {
    JTAG_TAP_TLR = 0,
    JTAG_TAP_RTI,
    JTAG_TAP_SELECT_DR,
    JTAG_TAP_CAPTURE_DR,
    JTAG_TAP_SHIFT_DR,
    JTAG_TAP_EXIT1_DR,
    JTAG_TAP_PAUSE_DR,
    JTAG_TAP_EXIT2_DR,
    JTAG_TAP_UPDATE_DR,
    JTAG_TAP_SELECT_IR,
    JTAG_TAP_CAPTURE_IR,
    JTAG_TAP_SHIFT_IR,
    JTAG_TAP_EXIT1_IR,
    JTAG_TAP_PAUSE_IR,
    JTAG_TAP_EXIT2_IR,
    JTAG_TAP_UPDATE_IR,
} JtagTapFsmState;

struct JtagTapState {
    DeviceState parent_obj;

    /* Configuration properties (QOM). */
    uint32_t idcode;
    uint32_t ir_width;
    uint32_t ir_capture;
    uint32_t idcode_ir;
    uint32_t user_ir;
    uint32_t user_dr_width;
    uint32_t user_value;

    /* Runtime TAP state (JtagTapFsmState). */
    uint32_t state;
    uint32_t ir;
    uint32_t ir_shift;
    uint32_t dr_shift;
    uint32_t dr_width;
};

#endif /* HW_MISC_JTAG_TAP_H */

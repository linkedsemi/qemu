/*
 * Linkedsemi CMU910PIX CALC_OTBN (OpenTitan Big Number accelerator) emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_LINKEDSEMI_OTBN_H
#define HW_MISC_LINKEDSEMI_OTBN_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"
#include "qemu/timer.h"

#define TYPE_LINKEDSEMI_OTBN "linkedsemi-otbn"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedsemiOtbnState, LINKEDSEMI_OTBN)

/* UM V0.6 §3.52: a 64 KiB aperture at 0x0110_0000 */
#define LINKEDSEMI_OTBN_MMIO_SIZE   0x10000

/*
 * Layout inside the aperture (UM V0.6 §3.52.2.12/2.13, p.4951):
 *
 *   0x0000 - 0x3FFF  CSRs (11 registers, see below)
 *   0x4000 - 0x5FFF  IMEM window, 8 KiB
 *   0x6000 - 0x7FFF  unused
 *   0x8000 - 0x8BFF  DMEM window, 3 KiB of a 32 KiB SRAM
 *   0x8C00 - 0xFFFF  unused
 *
 * The sizes match the kernel driver, which hard-codes OTBN_IMEM_SIZE 0x2000
 * and OTBN_DMEM_SIZE 0xc00 and rejects any transfer outside them, and the DT
 * binding, which documents "IMEM at 0x4000 (0x2000 bytes) and DMEM at 0x8000
 * (0xc00 bytes)".  The largest firmware is ~4.2 KiB and the P-521 firmware
 * fills the whole 3072-byte DMEM window.
 */
#define LINKEDSEMI_OTBN_CSR_SIZE    0x4000
#define LINKEDSEMI_OTBN_IMEM_OFF    0x4000
#define LINKEDSEMI_OTBN_IMEM_SIZE   0x2000
#define LINKEDSEMI_OTBN_IMEM_WORDS  (LINKEDSEMI_OTBN_IMEM_SIZE / 4)
#define LINKEDSEMI_OTBN_DMEM_OFF    0x8000
#define LINKEDSEMI_OTBN_DMEM_SIZE   0x0c00
#define LINKEDSEMI_OTBN_DMEM_WORDS  (LINKEDSEMI_OTBN_DMEM_SIZE / 4)

/* Control registers (UM §3.52.2.1-§3.52.2.11) */
#define LINKEDSEMI_R_OTBN_INTR_STATE       0x000
#define LINKEDSEMI_R_OTBN_INTR_ENABLE      0x004
#define LINKEDSEMI_R_OTBN_INTR_TEST        0x008
#define LINKEDSEMI_R_OTBN_ALERT_TEST       0x00c
#define LINKEDSEMI_R_OTBN_CMD              0x010
#define LINKEDSEMI_R_OTBN_CTRL             0x014
#define LINKEDSEMI_R_OTBN_STATUS           0x018
#define LINKEDSEMI_R_OTBN_ERR_BITS         0x01c
#define LINKEDSEMI_R_OTBN_FATAL_ALERT_CAUSE 0x020
#define LINKEDSEMI_R_OTBN_INSN_CNT         0x024
#define LINKEDSEMI_R_OTBN_LOAD_CHECKSUM    0x028

enum {
    LS_OTBN_CMD_EXECUTE = 0xd8,
    LS_OTBN_CMD_SEC_WIPE_DMEM = 0xc3,
    LS_OTBN_CMD_SEC_WIPE_IMEM = 0x1e,
    LS_OTBN_CMD_RESUME = 0xa6,
};

enum {
    LS_OTBN_STATUS_IDLE = 0x00,
    LS_OTBN_STATUS_BUSY_EXECUTE = 0x01,
    LS_OTBN_STATUS_BUSY_SEC_WIPE_DMEM = 0x02,
    LS_OTBN_STATUS_BUSY_SEC_WIPE_IMEM = 0x03,
    LS_OTBN_STATUS_BUSY_SEC_WIPE_INT = 0x04,
    LS_OTBN_STATUS_PAUSED = 0x05,
    LS_OTBN_STATUS_LOCKED = 0xff,
};

/* ERR_BITS bit positions (UM §3.52.2.8) */
enum {
    LS_OTBN_ERR_BAD_DATA_ADDR = 0,
    LS_OTBN_ERR_BAD_INSN_ADDR = 1,
    LS_OTBN_ERR_CALL_STACK = 2,
    LS_OTBN_ERR_ILLEGAL_INSN = 3,
    LS_OTBN_ERR_LOOP = 4,
    LS_OTBN_ERR_KEY_INVALID = 5,
    LS_OTBN_ERR_RND_REP_CHK_FAIL = 6,
    LS_OTBN_ERR_RND_FIPS_CHK_FAIL = 7,
    LS_OTBN_ERR_MAI_SOFTWARE_ERROR = 8,
    LS_OTBN_ERR_IMEM_INTG_VIOLATION = 16,
    LS_OTBN_ERR_DMEM_INTG_VIOLATION = 17,
    LS_OTBN_ERR_REG_INTG_VIOLATION = 18,
    LS_OTBN_ERR_BUS_INTG_VIOLATION = 19,
    LS_OTBN_ERR_BAD_INTERNAL_STATE = 20,
    LS_OTBN_ERR_ILLEGAL_BUS_ACCESS = 21,
    LS_OTBN_ERR_LIFECYCLE_ESCALATION = 22,
    LS_OTBN_ERR_FATAL_SOFTWARE = 23,
};

/* The eight fatal errors are mirrored in FATAL_ALERT_CAUSE[7:0] */
#define LS_OTBN_FATAL_ERR_FIRST   LS_OTBN_ERR_IMEM_INTG_VIOLATION

#define LS_OTBN_ERR_BITS_WMASK    0x00ff01ff   /* bits [23:16] and [8:0] */
#define LS_OTBN_FATAL_CAUSE_WMASK 0x000000ff

/* 0x000: INTR_STATE */
REG32(LINKEDSEMI_OTBN_INTR_STATE, LINKEDSEMI_R_OTBN_INTR_STATE)
    FIELD(LINKEDSEMI_OTBN_INTR_STATE, DONE, 0, 1)

/* 0x004: INTR_ENABLE */
REG32(LINKEDSEMI_OTBN_INTR_ENABLE, LINKEDSEMI_R_OTBN_INTR_ENABLE)
    FIELD(LINKEDSEMI_OTBN_INTR_ENABLE, DONE, 0, 1)

/* 0x008: INTR_TEST */
REG32(LINKEDSEMI_OTBN_INTR_TEST, LINKEDSEMI_R_OTBN_INTR_TEST)
    FIELD(LINKEDSEMI_OTBN_INTR_TEST, DONE, 0, 1)

/* 0x00c: ALERT_TEST */
REG32(LINKEDSEMI_OTBN_ALERT_TEST, LINKEDSEMI_R_OTBN_ALERT_TEST)
    FIELD(LINKEDSEMI_OTBN_ALERT_TEST, RECOV, 1, 1)
    FIELD(LINKEDSEMI_OTBN_ALERT_TEST, FATAL, 0, 1)

/* 0x010: CMD */
REG32(LINKEDSEMI_OTBN_CMD, LINKEDSEMI_R_OTBN_CMD)
    FIELD(LINKEDSEMI_OTBN_CMD, CMD, 0, 8)

/* 0x014: CTRL */
REG32(LINKEDSEMI_OTBN_CTRL, LINKEDSEMI_R_OTBN_CTRL)
    FIELD(LINKEDSEMI_OTBN_CTRL, SOFTWARE_ERRS_FATAL, 0, 1)

/* 0x018: STATUS */
REG32(LINKEDSEMI_OTBN_STATUS, LINKEDSEMI_R_OTBN_STATUS)
    FIELD(LINKEDSEMI_OTBN_STATUS, STATUS, 0, 8)

struct LinkedsemiOtbnState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;          /* 64 KiB container */
    MemoryRegion csr;            /* 0x0000-0x3fff     */
    MemoryRegion imem;           /* 0x4000-0x5fff     */
    MemoryRegion dmem;           /* 0x8000-0x8bff     */
    qemu_irq     irq;
    QEMUTimer   *timer;

    uint32_t     intr_state;
    uint32_t     intr_enable;
    uint32_t     ctrl;
    uint32_t     status;               /* LS_OTBN_STATUS_*  */
    uint32_t     err_bits;             /* clear on any write */
    uint32_t     fatal_alert_cause;
    uint32_t     insn_cnt;             /* clear on any write */
    uint32_t     load_checksum;

    uint32_t     imem_words[LINKEDSEMI_OTBN_IMEM_WORDS];
    uint32_t     dmem_words[LINKEDSEMI_OTBN_DMEM_WORDS];

    /* properties */
    uint32_t     reset_wipe_us;
    bool         warned_no_isa;
};

DeviceState *linkedsemi_otbn_create(hwaddr addr, qemu_irq irq);

#endif /* HW_MISC_LINKEDSEMI_OTBN_H */

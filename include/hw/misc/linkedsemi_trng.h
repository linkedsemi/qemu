/*
 * Linkedsemi CMU910PIX True Random Number Generator emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_MISC_LINKEDSEMI_TRNG_H
#define HW_MISC_LINKEDSEMI_TRNG_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"
#include "qemu/timer.h"

#define TYPE_LINKEDSEMI_TRNG "linkedsemi-trng"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedsemiTrngState, LINKEDSEMI_TRNG)

#define LINKEDSEMI_TRNG_MMIO_SIZE      0x1000
/* Highest register the manual defines is IA_CMD at 0x0b0 */
#define LINKEDSEMI_TRNG_REG_END        0x0b4

#define LINKEDSEMI_R_TRNG_CTRL         0x000
#define LINKEDSEMI_R_TRNG_MODE         0x004
#define LINKEDSEMI_R_TRNG_SMODE        0x008
#define LINKEDSEMI_R_TRNG_STAT         0x00c
#define LINKEDSEMI_R_TRNG_IE           0x010
#define LINKEDSEMI_R_TRNG_ISTAT        0x014
#define LINKEDSEMI_R_TRNG_ALARMS       0x018
#define LINKEDSEMI_R_TRNG_COREKIT_REL  0x01c
#define LINKEDSEMI_R_TRNG_FEATURES     0x020
#define LINKEDSEMI_R_TRNG_RAND(n)      (0x024 + 4 * (n))   /* n = 0..3  */
#define LINKEDSEMI_R_TRNG_NPA_DATA(n)  (0x034 + 4 * (n))   /* n = 0..15 */
#define LINKEDSEMI_R_TRNG_SEED(n)      (0x074 + 4 * (n))   /* n = 0..11 */
#define LINKEDSEMI_R_TRNG_IA_RDATA     0x0a4
#define LINKEDSEMI_R_TRNG_IA_WDATA     0x0a8
#define LINKEDSEMI_R_TRNG_IA_ADDR      0x0ac
#define LINKEDSEMI_R_TRNG_IA_CMD       0x0b0

/* CTRL.CMD */
enum {
    LS_TRNG_CMD_NOP = 0x0,
    LS_TRNG_CMD_GEN_NOISE = 0x1,
    LS_TRNG_CMD_GEN_NONCE = 0x2,
    LS_TRNG_CMD_CREATE_STATE = 0x3,
    LS_TRNG_CMD_RENEW_STATE = 0x4,
    LS_TRNG_CMD_REFRESH_ADDIN = 0x5,
    LS_TRNG_CMD_GEN_RANDOM = 0x6,
    LS_TRNG_CMD_ADVANCE_STATE = 0x7,
    LS_TRNG_CMD_RUN_KAT = 0x8,
    LS_TRNG_CMD_ZEROIZE = 0xf,
};

/* DRBG_STATE */
enum {
    LS_TRNG_DRBG_NOT_INIT = 0x0,    /* state is not initiated */
    LS_TRNG_DRBG_NS       = 0x1,    /* instantiated from the noise source */
    LS_TRNG_DRBG_HOST     = 0x2,    /* instantiated from a host nonce */
};

/* 0x000: CTRL */
REG32(LINKEDSEMI_TRNG_CTRL, LINKEDSEMI_R_TRNG_CTRL)
    FIELD(LINKEDSEMI_TRNG_CTRL, CMD, 0, 4)

/* 0x004: MODE  */
REG32(LINKEDSEMI_TRNG_MODE, LINKEDSEMI_R_TRNG_MODE)
    FIELD(LINKEDSEMI_TRNG_MODE, ADDIN_PRESENT, 4, 1)
    FIELD(LINKEDSEMI_TRNG_MODE, PRED_RESIST, 3, 1)
    FIELD(LINKEDSEMI_TRNG_MODE, KAT_SEL, 2, 1)
    FIELD(LINKEDSEMI_TRNG_MODE, KAT_VEC, 1, 1)
    FIELD(LINKEDSEMI_TRNG_MODE, SEC_ALG, 0, 1)

/* 0x008: SMODE */
REG32(LINKEDSEMI_TRNG_SMODE, LINKEDSEMI_R_TRNG_SMODE)
    FIELD(LINKEDSEMI_TRNG_SMODE, MAX_REJECTS, 2, 8)   /* reset 0xa */
    FIELD(LINKEDSEMI_TRNG_SMODE, SECURE_EN, 1, 1)
    FIELD(LINKEDSEMI_TRNG_SMODE, NONCE, 0, 1)

/* 0x00c: STAT */
REG32(LINKEDSEMI_TRNG_STAT, LINKEDSEMI_R_TRNG_STAT)
    FIELD(LINKEDSEMI_TRNG_STAT, BUSY, 31, 1)
    FIELD(LINKEDSEMI_TRNG_STAT, DRBG_STATE, 7, 2)
    FIELD(LINKEDSEMI_TRNG_STAT, SECURE, 6, 1)
    FIELD(LINKEDSEMI_TRNG_STAT, NONCE_MODE, 5, 1)
    FIELD(LINKEDSEMI_TRNG_STAT, SEC_ALG, 4, 1)
    FIELD(LINKEDSEMI_TRNG_STAT, LAST_CMD, 0, 4)

/* 0x010: IE */
REG32(LINKEDSEMI_TRNG_IE, LINKEDSEMI_R_TRNG_IE)
    FIELD(LINKEDSEMI_TRNG_IE, GLBL, 31, 1)
    FIELD(LINKEDSEMI_TRNG_IE, DONE, 4, 1)
    FIELD(LINKEDSEMI_TRNG_IE, ALARMS, 3, 1)
    FIELD(LINKEDSEMI_TRNG_IE, NOISE_RDY, 2, 1)
    FIELD(LINKEDSEMI_TRNG_IE, KAT_COMPLETED, 1, 1)
    FIELD(LINKEDSEMI_TRNG_IE, ZEROIZED, 0, 1)

/* 0x014: ISTAT */
REG32(LINKEDSEMI_TRNG_ISTAT, LINKEDSEMI_R_TRNG_ISTAT)
    FIELD(LINKEDSEMI_TRNG_ISTAT, DONE, 4, 1)
    FIELD(LINKEDSEMI_TRNG_ISTAT, ALARMS, 3, 1)
    FIELD(LINKEDSEMI_TRNG_ISTAT, NOISE_RDY, 2, 1)
    FIELD(LINKEDSEMI_TRNG_ISTAT, KAT_COMPLETED, 1, 1)
    FIELD(LINKEDSEMI_TRNG_ISTAT, ZEROIZED, 0, 1)

/* 0x018: ALARMS */
REG32(LINKEDSEMI_TRNG_ALARMS, LINKEDSEMI_R_TRNG_ALARMS)
    FIELD(LINKEDSEMI_TRNG_ALARMS, ILLEGAL_CMD_SEQ, 4, 1)
    FIELD(LINKEDSEMI_TRNG_ALARMS, FAILED_TEST_ID, 0, 4)

/* 0x01c: COREKIT_REL */
REG32(LINKEDSEMI_TRNG_COREKIT_REL, LINKEDSEMI_R_TRNG_COREKIT_REL)
    FIELD(LINKEDSEMI_TRNG_COREKIT_REL, EXT_ENUM, 28, 4)
    FIELD(LINKEDSEMI_TRNG_COREKIT_REL, EXT_VER, 16, 8)
    FIELD(LINKEDSEMI_TRNG_COREKIT_REL, REL_NUM, 0, 16)   /* reset 0x200a */

/* 0x020: FEATURES */
REG32(LINKEDSEMI_TRNG_FEATURES, LINKEDSEMI_R_TRNG_FEATURES)
    FIELD(LINKEDSEMI_TRNG_FEATURES, AES_256, 9, 1)
    FIELD(LINKEDSEMI_TRNG_FEATURES, PS_PRESENT, 8, 1)
    FIELD(LINKEDSEMI_TRNG_FEATURES, DIAG_LEVEL_NS, 7, 1)
    FIELD(LINKEDSEMI_TRNG_FEATURES, DIAG_LEVEL_CLP800, 4, 3)
    FIELD(LINKEDSEMI_TRNG_FEATURES, DIAG_LEVEL_ST_HLT, 1, 3)
    FIELD(LINKEDSEMI_TRNG_FEATURES, SECURE_RST_STATE, 0, 1)

/* 0x0ac: IA_ADDR */
REG32(LINKEDSEMI_TRNG_IA_ADDR, LINKEDSEMI_R_TRNG_IA_ADDR)
    FIELD(LINKEDSEMI_TRNG_IA_ADDR, ADDR, 0, 10)

/* 0x0b0: IA_CMD */
REG32(LINKEDSEMI_TRNG_IA_CMD, LINKEDSEMI_R_TRNG_IA_CMD)
    FIELD(LINKEDSEMI_TRNG_IA_CMD, GO, 31, 1)
    FIELD(LINKEDSEMI_TRNG_IA_CMD, W_NR, 0, 1)

/* DRBG command state machine */
typedef enum LinkedsemiTrngPhase {
    LS_TRNG_PHASE_S0 = 0,       /* uninstantiated, no seed pending */
    LS_TRNG_PHASE_S1,           /* uninstantiated, seed pending */
    LS_TRNG_PHASE_S2,           /* instantiated, no seed pending */
    LS_TRNG_PHASE_S3,           /* instantiated, seed pending */
    LS_TRNG_PHASE_S4,           /* alarm: an illegal sequence was refused */
} LinkedsemiTrngPhase;

struct LinkedsemiTrngState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;
    QEMUTimer   *cmd_timer;

    /* CTRL/STAT */
    uint32_t     mode, smode, ie, istat, alarms;
    bool         busy;               /* STAT.BUSY */
    uint8_t      last_cmd;           /* STAT.LAST_CMD */
    uint8_t      drbg_state;         /* STAT.DRBG_STATE */

    /* data */
    uint32_t     rand[4];            /* RAND0..3   */
    uint32_t     seed[12];           /* SEED0..11  */
    uint32_t     npa[16];            /* NPA_DATA0..15 */

    /* IAP, storage only */
    uint32_t     ia_rdata, ia_wdata, ia_addr, ia_cmd;

    /* RO version/feature */
    uint32_t     corekit_rel;        /* 0x0000200a */
    uint32_t     features;           /* 0 */

    uint32_t     phase;              /* LinkedsemiTrngPhase */
    uint8_t      seed_src;           /* LS_TRNG_DRBG_NS/_HOST, valid in S1/S3 */
};

DeviceState *linkedsemi_trng_create(hwaddr addr, qemu_irq irq);

#endif /* HW_MISC_LINKEDSEMI_TRNG_H */

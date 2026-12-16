/*
 * Linkedsemi CMU910PIX True Random Number Generator emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qemu/timer.h"
#include "qemu/guest-random.h"
#include "qapi/error.h"
#include "hw/misc/linkedsemi_trng.h"
#include "hw/irq.h"
#include "migration/vmstate.h"

#include "trace.h"

/*
 * What is modelled
 * ----------------
 * The 45 registers of UM V0.6 §3.44 and the command/status
 *   CTRL   write latches a command; a read returns the last one.  The manual
 *          states the readback value need not match the write (§3.44.2.1).
 *   STAT   BUSY / DRBG_STATE / SECURE / NONCE_MODE / SEC_ALG / LAST_CMD.
 *   IE     GLBL[31] gates the five sources DONE / ALARMS / NOISE_RDY /
 *          KAT_COMPLETED / ZEROIZED.
 *   ISTAT  the five source bits, write-one-to-clear.
 *   RAND   four words; GEN_RANDOM fills all 128 bits at once.
 *
 * Commands run asynchronously: the CTRL write only records LAST_CMD and
 * raises BUSY, and a short timer performs the work, drops BUSY and sets the
 * ISTAT bit.  The driver polls STAT before every command and then waits for
 * either ISTAT.DONE or the interrupt, so both paths behave like the silicon.
 *
 * Not modelled (all flagged in docs/system/riscv/cmu910-trng.md):
 *   - the AES-CTR DRBG, the conditioning function and the seven statistical
 *     tests: GEN_RANDOM copies 128 bits from the host CSPRNG into RAND0..3,
 *     and RUN_KAT reports success without running a test;
 *   - SEED0..11 and NPA_DATA0..15 are plain storage (nothing consumes them);
 *   - the indirect access port (IA_*) only stores its registers, IA_RDATA
 *     reads as zero;
 *   - COREKIT_REL reports a constant (REL_NUM = 0x200a, §3.44.2.8, p.4908)
 *     and FEATURES the manual reset value 0 (§3.44.2.9, p.4909).
 */

/* Command latency */
#define LINKEDSEMI_TRNG_CMD_DELAY_NS 1000000   /* 1 ms of BUSY time */
/* coreKit "2.00a": EXT_ENUM = GA, EXT_VER = 0, REL_NUM = 0x200a */
#define LINKEDSEMI_TRNG_COREKIT_REL_RESET 0x0000200a
/* SMODE.MAX_REJECTS resets to 10 (§3.44.2.3) */
#define LINKEDSEMI_TRNG_MAX_REJECTS_RESET 0xa

/* The five interrupt sources; IE and ISTAT use the same bit positions */
#define LINKEDSEMI_TRNG_INTR_MASK                       \
    (R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK |                \
     R_LINKEDSEMI_TRNG_ISTAT_ALARMS_MASK |              \
     R_LINKEDSEMI_TRNG_ISTAT_NOISE_RDY_MASK |           \
     R_LINKEDSEMI_TRNG_ISTAT_KAT_COMPLETED_MASK |       \
     R_LINKEDSEMI_TRNG_ISTAT_ZEROIZED_MASK)

#define LINKEDSEMI_TRNG_MODE_WMASK                       \
    (R_LINKEDSEMI_TRNG_MODE_ADDIN_PRESENT_MASK |         \
     R_LINKEDSEMI_TRNG_MODE_PRED_RESIST_MASK |           \
     R_LINKEDSEMI_TRNG_MODE_KAT_SEL_MASK |               \
     R_LINKEDSEMI_TRNG_MODE_KAT_VEC_MASK |               \
     R_LINKEDSEMI_TRNG_MODE_SEC_ALG_MASK)

#define LINKEDSEMI_TRNG_SMODE_WMASK                      \
    (R_LINKEDSEMI_TRNG_SMODE_MAX_REJECTS_MASK |          \
     R_LINKEDSEMI_TRNG_SMODE_SECURE_EN_MASK |            \
     R_LINKEDSEMI_TRNG_SMODE_NONCE_MASK)


QEMU_BUILD_BUG_ON((uint32_t)R_LINKEDSEMI_TRNG_IE_DONE_MASK !=
                  (uint32_t)R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK);
QEMU_BUILD_BUG_ON((uint32_t)R_LINKEDSEMI_TRNG_IE_ALARMS_MASK !=
                  (uint32_t)R_LINKEDSEMI_TRNG_ISTAT_ALARMS_MASK);
QEMU_BUILD_BUG_ON((uint32_t)R_LINKEDSEMI_TRNG_IE_NOISE_RDY_MASK !=
                  (uint32_t)R_LINKEDSEMI_TRNG_ISTAT_NOISE_RDY_MASK);
QEMU_BUILD_BUG_ON((uint32_t)R_LINKEDSEMI_TRNG_IE_KAT_COMPLETED_MASK !=
                  (uint32_t)R_LINKEDSEMI_TRNG_ISTAT_KAT_COMPLETED_MASK);
QEMU_BUILD_BUG_ON((uint32_t)R_LINKEDSEMI_TRNG_IE_ZEROIZED_MASK !=
                  (uint32_t)R_LINKEDSEMI_TRNG_ISTAT_ZEROIZED_MASK);

/* ==== helper function ==== */
static void linkedsemi_trng_update_irq(LinkedsemiTrngState *s)
{
    bool level = false;

    /* IE.GLBL is the global gate, each source needs IE and ISTAT set */
    if (s->ie & R_LINKEDSEMI_TRNG_IE_GLBL_MASK) {
        level = ((s->istat & s->ie & LINKEDSEMI_TRNG_INTR_MASK) != 0);
    }

    qemu_set_irq(s->irq, level);
}

static bool linkedsemi_trng_instantiated(LinkedsemiTrngState *s)
{
    return s->phase == LS_TRNG_PHASE_S2 || s->phase == LS_TRNG_PHASE_S3;
}

static bool linkedsemi_trng_test_mode(LinkedsemiTrngState *s)
{
    /* SMODE.SECURE_EN = 0 is test mode, which is also the reset value */
    return !FIELD_EX32(s->smode, LINKEDSEMI_TRNG_SMODE, SECURE_EN);
}

/* Drop every key material; used by ZEROIZE and by the alarm path. */
static void linkedsemi_trng_wipe(LinkedsemiTrngState *s)
{
    memset(s->seed, 0, sizeof(s->seed));
    memset(s->rand, 0, sizeof(s->rand));
    memset(s->npa, 0, sizeof(s->npa));
    s->drbg_state = LS_TRNG_DRBG_NOT_INIT;
    s->seed_src = LS_TRNG_DRBG_NOT_INIT;
}

static void linkedsemi_trng_illegal(LinkedsemiTrngState *s)
{
    s->alarms |= R_LINKEDSEMI_TRNG_ALARMS_ILLEGAL_CMD_SEQ_MASK;
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_ALARMS_MASK;
    s->phase = LS_TRNG_PHASE_S4;
    linkedsemi_trng_wipe(s);
}

static bool linkedsemi_trng_cmd_allowed(LinkedsemiTrngState *s, uint8_t cmd)
{
    if (s->phase == LS_TRNG_PHASE_S4) {
        /* the alarm state is left only by ZEROIZE or a device reset */
        return cmd == LS_TRNG_CMD_ZEROIZE || cmd == LS_TRNG_CMD_NOP;
    }

    switch (cmd) {
    case LS_TRNG_CMD_NOP:
    case LS_TRNG_CMD_GEN_NOISE:
    case LS_TRNG_CMD_RUN_KAT:
    case LS_TRNG_CMD_ZEROIZE:
        return true;
    case LS_TRNG_CMD_GEN_NONCE:
        /* STAT.NONCE_MODE gates CMD 2 (UM §3.44.2.4, p.4905) */
        return FIELD_EX32(s->smode, LINKEDSEMI_TRNG_SMODE, NONCE) != 0;
    case LS_TRNG_CMD_CREATE_STATE:
        return s->phase == LS_TRNG_PHASE_S1 ||
               s->phase == LS_TRNG_PHASE_S3;
    case LS_TRNG_CMD_RENEW_STATE:
        return s->phase == LS_TRNG_PHASE_S3;
    case LS_TRNG_CMD_REFRESH_ADDIN:
    case LS_TRNG_CMD_GEN_RANDOM:
    case LS_TRNG_CMD_ADVANCE_STATE:
        return linkedsemi_trng_instantiated(s);
    default:
        return false;
    }
}

/* NOP: nothing happens, the command still completes. */
static void linkedsemi_trng_nop(LinkedsemiTrngState *s)
{
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK;
}

/* GEN_NOISE (src = NS) / GEN_NONCE (src = HOST): replace the pending seed */
static void linkedsemi_trng_make_seed(LinkedsemiTrngState *s, uint8_t src)
{
    uint32_t seed[ARRAY_SIZE(s->seed)];

    qemu_guest_getrandom_nofail(seed, sizeof(seed));
    s->seed_src = src;

    switch (s->phase) {
    case LS_TRNG_PHASE_S0:
        s->phase = LS_TRNG_PHASE_S1;
        break;
    case LS_TRNG_PHASE_S2:
        s->phase = LS_TRNG_PHASE_S3;
        break;
    default:
        /* S1 / S3: the pending seed is replaced, the phase does not move */
        break;
    }

    /*
     * SEED0..11 are the host side of the seed (a nonce is written there), and
     * in test mode GEN_NOISE also exposes what the noise source produced:
     * NOISE_RDY reports that 512 bits of noise are ready (UM §3.44.2.6).
     */
    if (src == LS_TRNG_DRBG_NS && linkedsemi_trng_test_mode(s)) {
        memcpy(s->seed, seed, sizeof(s->seed));
        s->istat |= R_LINKEDSEMI_TRNG_ISTAT_NOISE_RDY_MASK;
    }

    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK;
}

static void linkedsemi_trng_gen_noise(LinkedsemiTrngState *s)
{
    linkedsemi_trng_make_seed(s, LS_TRNG_DRBG_NS);
}

static void linkedsemi_trng_gen_nonce(LinkedsemiTrngState *s)
{
    linkedsemi_trng_make_seed(s, LS_TRNG_DRBG_HOST);
}

/* CREATE_STATE: mix the pending seed into the DRBG and instantiate it */
static void linkedsemi_trng_create_state(LinkedsemiTrngState *s)
{
    s->drbg_state = s->seed_src;
    s->phase = LS_TRNG_PHASE_S2;
    /* one-shot seed: it is part of the DRBG state now, the registers clear */
    memset(s->seed, 0, sizeof(s->seed));
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK;
}

/* RENEW_STATE: reseed an instantiated DRBG, keeping how it was instantiated */
static void linkedsemi_trng_renew_state(LinkedsemiTrngState *s)
{
    s->phase = LS_TRNG_PHASE_S2;
    memset(s->seed, 0, sizeof(s->seed));
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK;
}

/* REFRESH_ADDIN: latch the additional input for the next generate */
static void linkedsemi_trng_refresh_addin(LinkedsemiTrngState *s)
{
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK;
}

/* GEN_RANDOM: 128 bits out; a pending seed is consumed by the generate */
static void linkedsemi_trng_gen_random(LinkedsemiTrngState *s)
{
    if (s->phase == LS_TRNG_PHASE_S3) {
        s->phase = LS_TRNG_PHASE_S2;
        memset(s->seed, 0, sizeof(s->seed));
    }

    qemu_guest_getrandom_nofail(s->rand, sizeof(s->rand));
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK;
}

/* ADVANCE_STATE: DRBG_Update without output, nothing visible changes */
static void linkedsemi_trng_advance_state(LinkedsemiTrngState *s)
{
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_DONE_MASK;
}

/*
 * RUN_KAT: the known-answer test is not modelled, so the command succeeds and
 * leaves the DRBG phase alone.  It has its own completion bit, not DONE
 * (UM §3.44.2.6).
 */
static void linkedsemi_trng_run_kat(LinkedsemiTrngState *s)
{
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_KAT_COMPLETED_MASK;
}

/* ZEROIZE: wipe everything and fall back to the reset phase */
static void linkedsemi_trng_zeroize(LinkedsemiTrngState *s)
{
    linkedsemi_trng_wipe(s);
    s->phase = LS_TRNG_PHASE_S0;
    s->istat |= R_LINKEDSEMI_TRNG_ISTAT_ZEROIZED_MASK;
}

/*
 * The DRBG command state machine (UM V0.6 §3.44).
 *
 * Besides the registers the model keeps only two hidden fields: the phase
 * below and seed_src (which kind of entropy the pending seed came from).
 * Every transition is one function, mirroring hw/watchdog/linkedsemi_wdt.c.
 *
 *   event            from               to
 *   ---------------  -----------------  ------------------------------------
 *   SYS_RST          any                S0
 *   NOP              any                unchanged
 *   GEN_NOISE        any                S1 / S3 (pending seed replaced)
 *   GEN_NONCE        any, NONCE = 1     S1 / S3
 *   CREATE_STATE     S1 / S3            S2 (seed consumed, DRBG_STATE = src)
 *   RENEW_STATE      S3                 S2 (seed consumed)
 *   REFRESH_ADDIN    S2 / S3            unchanged
 *   GEN_RANDOM       S2 / S3            S2 (a pending seed is consumed)
 *   ADVANCE_STATE    S2 / S3            unchanged
 *   RUN_KAT          any                unchanged (the KAT is not modelled)
 *   ZEROIZE          any                S0
 *   ILLEGAL          any                S4 (alarm + automatic zeroize)
 *
 * S4 is left only by ZEROIZE or a device reset.
 */
static void linkedsemi_trng_exec(LinkedsemiTrngState *s)
{
    if (!linkedsemi_trng_cmd_allowed(s, s->last_cmd)) {
        linkedsemi_trng_illegal(s);
        return;
    }

    switch (s->last_cmd) {
    case LS_TRNG_CMD_NOP:
        linkedsemi_trng_nop(s);
        break;
    case LS_TRNG_CMD_GEN_NOISE:
        linkedsemi_trng_gen_noise(s);
        break;
    case LS_TRNG_CMD_GEN_NONCE:
        linkedsemi_trng_gen_nonce(s);
        break;
    case LS_TRNG_CMD_CREATE_STATE:
        linkedsemi_trng_create_state(s);
        break;
    case LS_TRNG_CMD_RENEW_STATE:
        linkedsemi_trng_renew_state(s);
        break;
    case LS_TRNG_CMD_REFRESH_ADDIN:
        linkedsemi_trng_refresh_addin(s);
        break;
    case LS_TRNG_CMD_GEN_RANDOM:
        linkedsemi_trng_gen_random(s);
        break;
    case LS_TRNG_CMD_ADVANCE_STATE:
        linkedsemi_trng_advance_state(s);
        break;
    case LS_TRNG_CMD_RUN_KAT:
        linkedsemi_trng_run_kat(s);
        break;
    case LS_TRNG_CMD_ZEROIZE:
        linkedsemi_trng_zeroize(s);
        break;
    default:
        g_assert_not_reached();     /* filtered by cmd_allowed() */
    }
}

static void linkedsemi_trng_cmd_done(void *opaque)
{
    LinkedsemiTrngState *s = LINKEDSEMI_TRNG(opaque);

    linkedsemi_trng_exec(s);
    trace_linkedsemi_trng_done(s->last_cmd, s->phase, s->istat,
                              s->alarms);
    s->busy = false;
    linkedsemi_trng_update_irq(s);
}

/* ==== MMIO ==== */
static uint32_t linkedsemi_trng_stat_read(LinkedsemiTrngState *s)
{
    uint32_t value = 0;

    value = FIELD_DP32(value, LINKEDSEMI_TRNG_STAT, BUSY, s->busy);
    value = FIELD_DP32(value, LINKEDSEMI_TRNG_STAT, DRBG_STATE, s->drbg_state);
    value = FIELD_DP32(value, LINKEDSEMI_TRNG_STAT, SECURE,
                       FIELD_EX32(s->smode, LINKEDSEMI_TRNG_SMODE, SECURE_EN));
    value = FIELD_DP32(value, LINKEDSEMI_TRNG_STAT, NONCE_MODE,
                       FIELD_EX32(s->smode, LINKEDSEMI_TRNG_SMODE, NONCE));
    value = FIELD_DP32(value, LINKEDSEMI_TRNG_STAT, SEC_ALG,
                       FIELD_EX32(s->mode, LINKEDSEMI_TRNG_MODE, SEC_ALG));
    value = FIELD_DP32(value, LINKEDSEMI_TRNG_STAT, LAST_CMD, s->last_cmd);

    return value;
}

static uint64_t linkedsemi_trng_read(void *opaque, hwaddr offset,
                                     unsigned size)
{
    LinkedsemiTrngState *s = LINKEDSEMI_TRNG(opaque);
    uint32_t value = 0;

    if (offset >= LINKEDSEMI_TRNG_REG_END) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: read of undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return 0;
    }

    switch (offset) {
    case LINKEDSEMI_R_TRNG_CTRL:
        /* "reads return status", the value need not match (§3.44.2.1) */
        value = s->last_cmd;
        break;
    case LINKEDSEMI_R_TRNG_MODE:
        value = s->mode;
        break;
    case LINKEDSEMI_R_TRNG_SMODE:
        value = s->smode;
        break;
    case LINKEDSEMI_R_TRNG_STAT:
        value = linkedsemi_trng_stat_read(s);
        break;
    case LINKEDSEMI_R_TRNG_IE:
        value = s->ie;
        break;
    case LINKEDSEMI_R_TRNG_ISTAT:
        value = s->istat;
        break;
    case LINKEDSEMI_R_TRNG_ALARMS:
        value = s->alarms;
        break;
    case LINKEDSEMI_R_TRNG_COREKIT_REL:
        value = s->corekit_rel;
        break;
    case LINKEDSEMI_R_TRNG_FEATURES:
        value = s->features;
        break;
    case LINKEDSEMI_R_TRNG_RAND(0) ... LINKEDSEMI_R_TRNG_RAND(3):
        value = s->rand[(offset - LINKEDSEMI_R_TRNG_RAND(0)) >> 2];
        break;
    case LINKEDSEMI_R_TRNG_NPA_DATA(0) ... LINKEDSEMI_R_TRNG_NPA_DATA(15):
        value = s->npa[(offset - LINKEDSEMI_R_TRNG_NPA_DATA(0)) >> 2];
        break;
    case LINKEDSEMI_R_TRNG_SEED(0) ... LINKEDSEMI_R_TRNG_SEED(11):
        value = s->seed[(offset - LINKEDSEMI_R_TRNG_SEED(0)) >> 2];
        break;
    case LINKEDSEMI_R_TRNG_IA_RDATA:
        value = s->ia_rdata;
        break;
    case LINKEDSEMI_R_TRNG_IA_WDATA:
        value = s->ia_wdata;
        break;
    case LINKEDSEMI_R_TRNG_IA_ADDR:
        value = s->ia_addr;
        break;
    case LINKEDSEMI_R_TRNG_IA_CMD:
        value = s->ia_cmd;
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                        "%s: read of undefined register at 0x%04" HWADDR_PRIx
                        " (size %u)\n", __func__, offset, size);
        break;
    }

    trace_linkedsemi_trng_read(offset, value);
    return value;
}

static void linkedsemi_trng_cmd_write(LinkedsemiTrngState *s, uint32_t value)
{
    if (s->busy) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: command 0x%x issued while BUSY\n", __func__,
                      FIELD_EX32(value, LINKEDSEMI_TRNG_CTRL, CMD));
        return;
    }

    s->last_cmd = FIELD_EX32(value, LINKEDSEMI_TRNG_CTRL, CMD);
    trace_linkedsemi_trng_cmd(s->last_cmd);
    s->busy = true;
    timer_mod(s->cmd_timer,
              qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
              LINKEDSEMI_TRNG_CMD_DELAY_NS);
}

static void linkedsemi_trng_write(void *opaque, hwaddr offset, uint64_t data,
                                  unsigned size)
{
    LinkedsemiTrngState *s = LINKEDSEMI_TRNG(opaque);
    uint32_t value = (uint32_t)data;

    trace_linkedsemi_trng_write(offset, value);

    if (offset >= LINKEDSEMI_TRNG_REG_END) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        return;
    }

    switch (offset) {
    case LINKEDSEMI_R_TRNG_CTRL:
        linkedsemi_trng_cmd_write(s, value);
        break;
    case LINKEDSEMI_R_TRNG_MODE:
        /* the other bits are reserved, read as zero */
        s->mode = value & LINKEDSEMI_TRNG_MODE_WMASK;
        break;
    case LINKEDSEMI_R_TRNG_SMODE:
        s->smode = value & LINKEDSEMI_TRNG_SMODE_WMASK;
        break;
    case LINKEDSEMI_R_TRNG_STAT:
    case LINKEDSEMI_R_TRNG_COREKIT_REL:
    case LINKEDSEMI_R_TRNG_FEATURES:
    case LINKEDSEMI_R_TRNG_IA_RDATA:
    case LINKEDSEMI_R_TRNG_RAND(0) ... LINKEDSEMI_R_TRNG_RAND(3):
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to read-only register 0x%04" HWADDR_PRIx
                      "\n", __func__, offset);
        break;
    case LINKEDSEMI_R_TRNG_IE:
        s->ie = value & (R_LINKEDSEMI_TRNG_IE_GLBL_MASK |
                         LINKEDSEMI_TRNG_INTR_MASK);
        linkedsemi_trng_update_irq(s);
        break;
    case LINKEDSEMI_R_TRNG_ISTAT:
        /* W1C */
        s->istat &= ~value;
        linkedsemi_trng_update_irq(s);
        break;
    case LINKEDSEMI_R_TRNG_ALARMS:
        /* the manual types the fields rw; treat a write as W1C */
        s->alarms &= ~value;
        break;
    case LINKEDSEMI_R_TRNG_NPA_DATA(0) ... LINKEDSEMI_R_TRNG_NPA_DATA(15):
        s->npa[(offset - LINKEDSEMI_R_TRNG_NPA_DATA(0)) >> 2] = value;
        break;
    case LINKEDSEMI_R_TRNG_SEED(0) ... LINKEDSEMI_R_TRNG_SEED(11):
        s->seed[(offset - LINKEDSEMI_R_TRNG_SEED(0)) >> 2] = value;
        break;
    case LINKEDSEMI_R_TRNG_IA_WDATA:
        s->ia_wdata = value;
        break;
    case LINKEDSEMI_R_TRNG_IA_ADDR:
        s->ia_addr = value & R_LINKEDSEMI_TRNG_IA_ADDR_ADDR_MASK;
        break;
    case LINKEDSEMI_R_TRNG_IA_CMD:
        /*
         * GO / W_nR are latched only: the internal access port is not
         * modelled, so no read or write ever reaches the register file.
         */
        s->ia_cmd = value;
        break;
    default:
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write to undefined register at 0x%04" HWADDR_PRIx
                      " (size %u)\n", __func__, offset, size);
        break;
    }
}

static const MemoryRegionOps linkedsemi_trng_ops = {
    .read = linkedsemi_trng_read,
    .write = linkedsemi_trng_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
        .unaligned = false,
    },
};

/* ==== QOM ==== */
static void linkedsemi_trng_realize(DeviceState *dev, Error **errp)
{
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    LinkedsemiTrngState *s = LINKEDSEMI_TRNG(dev);

    memory_region_init_io(&s->iomem, OBJECT(s), &linkedsemi_trng_ops, s,
                          TYPE_LINKEDSEMI_TRNG, LINKEDSEMI_TRNG_MMIO_SIZE);
    sysbus_init_mmio(sbd, &s->iomem);
    sysbus_init_irq(sbd, &s->irq);

    s->cmd_timer = timer_new_ns(QEMU_CLOCK_VIRTUAL,
                                linkedsemi_trng_cmd_done, s);
}

static void linkedsemi_trng_unrealize(DeviceState *dev)
{
    LinkedsemiTrngState *s = LINKEDSEMI_TRNG(dev);

    timer_free(s->cmd_timer);
}

static void linkedsemi_trng_reset(DeviceState *dev)
{
    LinkedsemiTrngState *s = LINKEDSEMI_TRNG(dev);

    timer_del(s->cmd_timer);

    s->mode = 0;
    s->smode = FIELD_DP32(0, LINKEDSEMI_TRNG_SMODE, MAX_REJECTS,
                          LINKEDSEMI_TRNG_MAX_REJECTS_RESET);
    s->ie = 0;
    s->istat = 0;
    s->alarms = 0;
    s->busy = false;
    s->last_cmd = LS_TRNG_CMD_NOP;
    s->drbg_state = LS_TRNG_DRBG_NOT_INIT;

    memset(s->rand, 0, sizeof(s->rand));
    memset(s->seed, 0, sizeof(s->seed));
    memset(s->npa, 0, sizeof(s->npa));

    s->ia_rdata = 0;
    s->ia_wdata = 0;
    s->ia_addr = 0;
    s->ia_cmd = 0;

    s->corekit_rel = LINKEDSEMI_TRNG_COREKIT_REL_RESET;
    s->features = 0;

    s->phase = LS_TRNG_PHASE_S0;
    s->seed_src = LS_TRNG_DRBG_NOT_INIT;

    linkedsemi_trng_update_irq(s);
}

static int linkedsemi_trng_post_load(void *opaque, int version_id)
{
    LinkedsemiTrngState *s = LINKEDSEMI_TRNG(opaque);

    /*
     * A command was still in flight when the snapshot was taken: let it run
     * its remaining latency on the destination instead of dropping it.
     */
    if (s->busy) {
        timer_mod(s->cmd_timer,
                  qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) +
                  LINKEDSEMI_TRNG_CMD_DELAY_NS);
    }

    linkedsemi_trng_update_irq(s);

    return 0;
}

static const VMStateDescription vmstate_linkedsemi_trng = {
    .name = TYPE_LINKEDSEMI_TRNG,
    .version_id = 1,
    .minimum_version_id = 1,
    .post_load = linkedsemi_trng_post_load,
    .fields = (VMStateField[]) {
        VMSTATE_UINT32(mode, LinkedsemiTrngState),
        VMSTATE_UINT32(smode, LinkedsemiTrngState),
        VMSTATE_UINT32(ie, LinkedsemiTrngState),
        VMSTATE_UINT32(istat, LinkedsemiTrngState),
        VMSTATE_UINT32(alarms, LinkedsemiTrngState),
        VMSTATE_BOOL(busy, LinkedsemiTrngState),
        VMSTATE_UINT8(last_cmd, LinkedsemiTrngState),
        VMSTATE_UINT8(drbg_state, LinkedsemiTrngState),
        VMSTATE_UINT32_ARRAY(rand, LinkedsemiTrngState, 4),
        VMSTATE_UINT32_ARRAY(seed, LinkedsemiTrngState, 12),
        VMSTATE_UINT32_ARRAY(npa, LinkedsemiTrngState, 16),
        VMSTATE_UINT32(ia_rdata, LinkedsemiTrngState),
        VMSTATE_UINT32(ia_wdata, LinkedsemiTrngState),
        VMSTATE_UINT32(ia_addr, LinkedsemiTrngState),
        VMSTATE_UINT32(ia_cmd, LinkedsemiTrngState),
        VMSTATE_UINT32(corekit_rel, LinkedsemiTrngState),
        VMSTATE_UINT32(features, LinkedsemiTrngState),
        VMSTATE_UINT32(phase, LinkedsemiTrngState),
        VMSTATE_UINT8(seed_src, LinkedsemiTrngState),
        VMSTATE_END_OF_LIST()
    },
};

static void linkedsemi_trng_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->desc = "Linkedsemi CMU910PIX NIST SP800-90 TRNG";
    dc->realize = linkedsemi_trng_realize;
    dc->unrealize = linkedsemi_trng_unrealize;
    dc->reset = linkedsemi_trng_reset;
    dc->vmsd = &vmstate_linkedsemi_trng;
}

static const TypeInfo linkedsemi_trng_info = {
    .name          = TYPE_LINKEDSEMI_TRNG,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(LinkedsemiTrngState),
    .class_init    = linkedsemi_trng_class_init,
};

static void linkedsemi_trng_register_types(void)
{
    type_register_static(&linkedsemi_trng_info);
}

type_init(linkedsemi_trng_register_types)

DeviceState *linkedsemi_trng_create(hwaddr addr, qemu_irq irq)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_TRNG);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

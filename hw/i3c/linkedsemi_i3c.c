/*
 * Linkedsemi I3C SDR-only controller
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qemu/bitops.h"
#include "hw/i3c/linkedsemi_i3c.h"
#include "hw/irq.h"
#include "hw/qdev-properties.h"
#include "qapi/error.h"
#include "migration/vmstate.h"
#include "trace.h"

/* Register offsets */
#define R_CFGR              0x000
#define R_SCONFIG           0x004
#define R_SDMACTRL          0x020
#define R_SDATACTRL         0x02c
#define R_TIMINGR0          0x080
#define R_TIMINGR1          0x084
#define R_TIMINGR2          0x088
#define R_CR                0x08c
#define R_SR                0x090
#define R_TDR               0x094
#define R_RDR               0x098
#define R_CCCMASK           0x10c
#define R_ERRWARNMASK       0x110
#define R_DEVR1             0x140
#define R_DEVR2             0x144
#define R_DEVR3             0x148
#define R_DEVR4             0x14c
#define R_IER               0x150
#define R_CEVR              0x154
#define R_EVR               0x158
#define R_RIBIDATA          0x15c
#define R_SER               0x160
#define R_RMR               0x164

/* CFGR */
#define CFGR_MASTER_EN      BIT(0)
#define CFGR_TSFSET         BIT(30)
#define CFGR_SMODE          BIT(18)
#define CFGR_CFLUSH         BIT(21)
#define CFGR_SFLUSH         BIT(17)
#define CFGR_TXFLUSH        BIT(13)
#define CFGR_RXFLUSH        BIT(9)

/* SCONFIG.SLVENA: select the target role. */
#define SCONFIG_SLVENA      BIT(0)

/* EVR / IER / CEVR */
#define EVR_CFEF            BIT(0)
#define EVR_TXFEF           BIT(1)
#define EVR_CFNFF           BIT(2)
#define EVR_SFNEF           BIT(3)
#define EVR_TXFNFF          BIT(4)
#define EVR_RXFNEF          BIT(5)
#define EVR_CFFF            BIT(6)
#define EVR_TXFF            BIT(7)
#define EVR_RXEF            BIT(8)
#define EVR_FCF             BIT(9)
#define EVR_RXTGTENDF       BIT(10)
#define EVR_ERRF            BIT(11)
#define EVR_IBIF            BIT(15)
#define EVR_CRF             BIT(17)
#define EVR_HJF             BIT(19)

/* SR */
#define SR_MID_SHIFT        24
#define SR_DIR              BIT(18)
#define SR_ABT              BIT(17)
#define SR_XDCNT_MASK       0xffff

/* CR */
#define CR_MEND             BIT(31)
#define CR_MTYPE_SHIFT      27
#define CR_MTYPE_MASK       (0xfU << CR_MTYPE_SHIFT)
#define CR_ADDR_MASK        (0x7fU << 17)
#define CR_ADDR_SHIFT       17
#define CR_RNW              BIT(16)
#define CR_CCC_MASK         (0xffU << 16)
#define CR_CCC_SHIFT        16
#define CR_DCNT_MASK        0xffff

#define MTYPE_RELEASE       0
#define MTYPE_HEADER        1
#define MTYPE_PRIVATE       2
#define MTYPE_DIRECT        3
#define MTYPE_LEGACY_I2C    4
#define MTYPE_CCC           6

/* SER */
#define SER_DOVR            BIT(6)
#define SER_COVR            BIT(7)
#define SER_ANACK           BIT(8)
#define SER_DNACK           BIT(9)

#define EVR_LATCH_MASK      (EVR_FCF | EVR_RXTGTENDF | EVR_ERRF | EVR_IBIF | \
                             EVR_CRF | EVR_HJF)

static uint32_t ls_reg(LinkedsemiI3CState *s, unsigned off)
{
    return s->regs[off >> 2];
}

static void ls_set_reg(LinkedsemiI3CState *s, unsigned off, uint32_t val)
{
    s->regs[off >> 2] = val;
}

static bool ls_smode(LinkedsemiI3CState *s)
{
    return ls_reg(s, R_CFGR) & CFGR_SMODE;
}


static uint32_t ls_evr_value(LinkedsemiI3CState *s)
{
    uint32_t evr = s->evr & EVR_LATCH_MASK;

    if (fifo8_is_empty(&s->tx_fifo)) {
        evr |= EVR_TXFEF;
    }
    if (!fifo8_is_full(&s->tx_fifo)) {
        evr |= EVR_TXFNFF;
    } else {
        evr |= EVR_TXFF;
    }
    if (!fifo8_is_empty(&s->rx_fifo)) {
        evr |= EVR_RXFNEF;
    } else {
        evr |= EVR_RXEF;
    }
    if (!fifo32_is_empty(&s->status_fifo)) {
        evr |= EVR_SFNEF;
    }
    if (s->ctrl_pending) {
        evr |= EVR_CFNFF;
    } else {
        evr |= EVR_CFEF;
    }
    return evr;
}

static void ls_update_irq(LinkedsemiI3CState *s)
{
    bool level = (ls_evr_value(s) & ls_reg(s, R_IER)) != 0;

    qemu_set_irq(s->irq, level);
}

static void ls_flush_fifos(LinkedsemiI3CState *s)
{
    fifo8_reset(&s->tx_fifo);
    fifo8_reset(&s->rx_fifo);
    fifo32_reset(&s->status_fifo);
}

static void ls_end_bus(LinkedsemiI3CState *s)
{
    if (!s->frame_open) {
        return;
    }
    if (s->is_i2c) {
        legacy_i2c_end_transfer(s->bus);
    } else {
        i3c_end_transfer(s->bus);
    }
    s->frame_open = false;
}

static void ls_error(LinkedsemiI3CState *s, uint32_t ser)
{
    ls_set_reg(s, R_SER, ls_reg(s, R_SER) | ser);
    s->evr |= EVR_ERRF;
    s->state = LS_I3C_IDLE;
    s->ctrl_pending = false;
    s->remaining = 0;
    ls_end_bus(s);
    ls_update_irq(s);
}

static void ls_status_push(LinkedsemiI3CState *s, uint32_t xdcnt)
{
    s->sr = ((s->msg_mid & 0xff) << SR_MID_SHIFT) |
            (s->is_read ? SR_DIR : 0) |
            (s->abort_read ? SR_ABT : 0) |
            (xdcnt & SR_XDCNT_MASK);
    s->msg_mid++;

    /* In normal mode (SMODE=0) M_SR is a single status register; the S-FIFO
     * and its not-empty flag only exist in SMODE=1 (see M_CFGR.smode and the
     * M_INTR_RAW.sfnf description). */
    if (ls_smode(s)) {
        if (!fifo32_is_full(&s->status_fifo)) {
            fifo32_push(&s->status_fifo, s->sr);
        } else {
            ls_set_reg(s, R_SER, ls_reg(s, R_SER) | SER_COVR);
            s->evr |= EVR_ERRF;
        }
    }
}

static void ls_complete_message(LinkedsemiI3CState *s)
{
    bool mend = s->cur_cr & CR_MEND;

    ls_status_push(s, s->xfer_count);

    s->remaining = 0;
    s->abort_read = false;

    if (mend) {
        ls_end_bus(s);
        s->evr |= EVR_FCF;
        s->ctrl_pending = false;
        s->state = LS_I3C_IDLE;
    } else {
        s->ctrl_pending = true;
        s->state = LS_I3C_WAIT_CR;
    }
    ls_update_irq(s);
}

static void ls_tx_pump(LinkedsemiI3CState *s)
{
    while (s->remaining > 0 && !fifo8_is_empty(&s->tx_fifo)) {
        uint8_t byte = fifo8_pop(&s->tx_fifo);

        if (s->is_i2c) {
            if (legacy_i2c_send(s->bus, byte)) {
                ls_error(s, SER_DNACK);
                return;
            }
        } else {
            uint32_t sent = 0;

            if (i3c_send(s->bus, &byte, 1, &sent) || sent != 1) {
                ls_error(s, SER_DNACK);
                return;
            }
        }
        s->xfer_count++;
        s->remaining--;
    }

    if (s->remaining == 0) {
        ls_complete_message(s);
    } else {
        ls_update_irq(s);
    }
}

static void ls_rx_fill(LinkedsemiI3CState *s)
{
    while (s->remaining > 0 && !fifo8_is_full(&s->rx_fifo)) {
        uint8_t buf[LS_I3C_FIFO_DEPTH];
        uint32_t space = fifo8_num_free(&s->rx_fifo);
        uint32_t want = MIN(space, s->remaining);
        uint32_t got = 0;

        if (want > sizeof(buf)) {
            want = sizeof(buf);
        }

        if (s->is_i2c) {
            got = want;
            for (uint32_t i = 0; i < want; i++) {
                buf[i] = legacy_i2c_recv(s->bus);
            }
            memset(buf + want, 0, sizeof(buf) - want);
        } else {
            memset(buf, 0, sizeof(buf));
            if (i3c_recv(s->bus, buf, want, &got)) {
                ls_error(s, SER_DNACK);
                return;
            }
        }

        for (uint32_t i = 0; i < got; i++) {
            fifo8_push(&s->rx_fifo, buf[i]);
        }
        s->xfer_count += got;
        s->remaining -= got;

        if (got == 0) {
            /* Target terminated the read early. */
            s->abort_read = true;
            s->remaining = 0;
            break;
        }
    }

    if (s->remaining == 0) {
        ls_complete_message(s);
    } else {
        ls_update_irq(s);
    }
}

static int ls_start_bus(LinkedsemiI3CState *s, uint8_t addr, bool rnw)
{
    int ret;

    if (s->is_i2c) {
        ret = legacy_i2c_start_transfer(s->bus, addr, rnw);
    } else {
        ret = i3c_start_transfer(s->bus, addr, rnw);
    }
    if (ret) {
        ls_error(s, SER_ANACK);
        return -1;
    }
    s->frame_open = true;
    return 0;
}

static void ls_daa_next(LinkedsemiI3CState *s)
{
    uint8_t buf[8];
    uint32_t got = 0;

    if (i3c_start_transfer(s->bus, I3C_BROADCAST, false)) {
        /* No more targets with address 0. */
        ls_end_bus(s);
        ls_status_push(s, s->daa_targets);
        s->evr |= EVR_FCF;
        s->state = LS_I3C_IDLE;
        s->ctrl_pending = false;
        ls_update_irq(s);
        return;
    }

    s->frame_open = true;
    memset(buf, 0xff, sizeof(buf));
    if (i3c_recv(s->bus, buf, sizeof(buf), &got) || got != sizeof(buf)) {
        ls_error(s, SER_DNACK);
        return;
    }

    for (uint32_t i = 0; i < sizeof(buf); i++) {
        fifo8_push(&s->rx_fifo, buf[i]);
    }
    s->daa_targets++;
    s->state = LS_I3C_DAA_WAIT_ADDR;
    ls_update_irq(s);
}

static void ls_daa_start(LinkedsemiI3CState *s)
{
    uint8_t ccc = I3C_CCC_ENTDAA;
    uint32_t sent = 0;

    if (i3c_start_transfer(s->bus, I3C_BROADCAST, false)) {
        ls_error(s, SER_ANACK);
        return;
    }
    s->frame_open = true;
    if (i3c_send(s->bus, &ccc, 1, &sent) || sent != 1) {
        ls_error(s, SER_DNACK);
        return;
    }
    s->daa_targets = 0;
    ls_daa_next(s);
}

static void ls_ccc_start(LinkedsemiI3CState *s)
{
    unsigned ccc = (s->cur_cr >> CR_CCC_SHIFT) & 0xff;
    uint32_t sent = 0;
    uint8_t byte = ccc;

    if (ccc == I3C_CCC_ENTDAA) {
        ls_daa_start(s);
        return;
    }

    if (i3c_start_transfer(s->bus, I3C_BROADCAST, false)) {
        ls_error(s, SER_ANACK);
        return;
    }
    s->frame_open = true;
    if (i3c_send(s->bus, &byte, 1, &sent) || sent != 1) {
        ls_error(s, SER_DNACK);
        return;
    }

    s->remaining = s->cur_cr & CR_DCNT_MASK;
    if (s->remaining > 0) {
        s->state = LS_I3C_CCC_TX;
        ls_tx_pump(s);
    } else {
        ls_complete_message(s);
    }
}

static void ls_control_word(LinkedsemiI3CState *s, uint32_t cr)
{
    unsigned mtype = (cr >> CR_MTYPE_SHIFT) & 0xf;

    /* MID counts messages within a frame and restarts at 0 for a new one. */
    if (!s->frame_open) {
        s->msg_mid = 0;
    }

    s->cur_cr = cr;
    s->ctrl_pending = false;
    s->xfer_count = 0;
    s->abort_read = false;
    s->remaining = cr & CR_DCNT_MASK;
    /* CCCs always carry a write header; bit 16 is part of the CCC code. */
    s->is_read = (mtype == MTYPE_CCC) ? false : !!(cr & CR_RNW);
    s->addr = (cr >> CR_ADDR_SHIFT) & 0x7f;
    s->is_i2c = (mtype == MTYPE_LEGACY_I2C);

    switch (mtype) {
    case MTYPE_PRIVATE:
    case MTYPE_LEGACY_I2C:
    case MTYPE_DIRECT:
        if (ls_start_bus(s, s->addr, s->is_read)) {
            return;
        }
        if (s->is_read) {
            s->state = LS_I3C_RX;
            ls_rx_fill(s);
        } else {
            s->state = LS_I3C_TX;
            ls_tx_pump(s);
        }
        break;
    case MTYPE_CCC:
        ls_ccc_start(s);
        break;
    case MTYPE_HEADER:
    case MTYPE_RELEASE:
    default:
        qemu_log_mask(LOG_UNIMP,
                      "%s: unsupported message type %u (CR=0x%08x)\n",
                      TYPE_LINKEDSEMI_I3C, mtype, cr);
        ls_error(s, SER_COVR);
        break;
    }
}

static uint32_t ls_rdr_pop(LinkedsemiI3CState *s)
{
    uint8_t byte = 0;

    if (!fifo8_is_empty(&s->rx_fifo)) {
        byte = fifo8_pop(&s->rx_fifo);
        if (s->state == LS_I3C_RX && s->remaining > 0) {
            ls_rx_fill(s);
        } else {
            ls_update_irq(s);
        }
    }
    return byte;
}

static void ls_tdr_push(LinkedsemiI3CState *s, uint32_t value)
{
    uint8_t byte = value & 0xff;

    if (s->state == LS_I3C_DAA_WAIT_ADDR) {
        uint8_t addr = (byte >> 1) & 0x7f;
        uint32_t sent = 0;

        if (i3c_send(s->bus, &addr, 1, &sent) || sent != 1) {
            ls_error(s, SER_DNACK);
            return;
        }
        ls_daa_next(s);
        return;
    }

    if (fifo8_is_full(&s->tx_fifo)) {
        ls_set_reg(s, R_SER, ls_reg(s, R_SER) | SER_DOVR);
        s->evr |= EVR_ERRF;
        ls_update_irq(s);
        return;
    }

    fifo8_push(&s->tx_fifo, byte);

    if (s->state == LS_I3C_TX || s->state == LS_I3C_CCC_TX) {
        ls_tx_pump(s);
    } else {
        ls_update_irq(s);
    }
}

static void ls_cfgr_write(LinkedsemiI3CState *s, uint32_t val)
{
    if (val & CFGR_CFLUSH) {
        s->ctrl_pending = false;
    }
    if (val & CFGR_SFLUSH) {
        fifo32_reset(&s->status_fifo);
    }
    if (val & CFGR_TXFLUSH) {
        fifo8_reset(&s->tx_fifo);
    }
    if (val & CFGR_RXFLUSH) {
        fifo8_reset(&s->rx_fifo);
    }

    /* TSFSET is a write-only software trigger and always reads as 0. */
    if (val & CFGR_TSFSET) {
        s->ctrl_pending = true;
        s->state = LS_I3C_WAIT_CR;
    }

    /* The flush/trigger bits are self-clearing; all other bits are RW and
     * must be replaced (writing 0 clears them). */
    ls_set_reg(s, R_CFGR,
               val & ~(CFGR_TSFSET | CFGR_CFLUSH | CFGR_SFLUSH |
                       CFGR_TXFLUSH | CFGR_RXFLUSH));
    ls_update_irq(s);
}

static void ls_sdatactrl_write(LinkedsemiI3CState *s, uint32_t val)
{
    uint32_t reg = ls_reg(s, R_SDATACTRL);

    if (val & BIT(3)) { /* UNLOCK */
        reg &= ~(0x3U << 4 | 0x3U << 6);
        reg |= val & (0x3U << 4 | 0x3U << 6);
    }
    if (val & BIT(1)) { /* FLUSHFB */
        fifo8_reset(&s->rx_fifo);
    }
    if (val & BIT(0)) { /* FLUSHTB */
        fifo8_reset(&s->tx_fifo);
    }
    ls_set_reg(s, R_SDATACTRL, reg);
    ls_update_irq(s);
}

static uint64_t ls_read(void *opaque, hwaddr offset, unsigned size)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C(opaque);
    uint32_t val;

    switch (offset) {
    case R_CFGR:
        val = ls_reg(s, R_CFGR);
        break;
    case R_SDATACTRL:
        val = ls_reg(s, R_SDATACTRL);
        val &= ~(0x1fU << 16 | 0x1fU << 24 | BIT(30) | BIT(31));
        val |= (fifo8_num_used(&s->tx_fifo) & 0x1f) << 16;
        val |= (fifo8_num_used(&s->rx_fifo) & 0x1f) << 24;
        if (fifo8_is_empty(&s->rx_fifo)) {
            val |= BIT(31);
        }
        if (fifo8_is_full(&s->tx_fifo)) {
            val |= BIT(30);
        }
        break;
    case R_CCCMASK:
    case R_ERRWARNMASK:
    case R_DEVR1:
    case R_DEVR2:
    case R_DEVR3:
    case R_DEVR4:
    case R_IER:
    case R_RMR:
    case R_SCONFIG:
    case R_SDMACTRL:
    case R_TIMINGR0:
    case R_TIMINGR1:
    case R_TIMINGR2:
        val = ls_reg(s, offset);
        break;
    case R_SR:
        if (ls_smode(s) && !fifo32_is_empty(&s->status_fifo)) {
            s->sr = fifo32_pop(&s->status_fifo);
        }
        val = s->sr;
        break;
    case R_CR:
    case R_TDR:
    case R_CEVR:
        val = 0;
        break;
    case R_EVR:
        val = ls_evr_value(s);
        break;
    case R_RIBIDATA:
        val = ls_reg(s, R_RIBIDATA);
        break;
    case R_SER:
        val = ls_reg(s, R_SER);
        break;
    case R_RDR:
        val = ls_rdr_pop(s);
        break;
    default:
        val = 0;
        break;
    }

    trace_linkedsemi_i3c_read(offset, val);
    return val;
}

static void ls_write(void *opaque, hwaddr offset, uint64_t value,
                     unsigned size)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C(opaque);
    uint32_t val = value;

    trace_linkedsemi_i3c_write(offset, val);

    switch (offset) {
    case R_CFGR:
        ls_cfgr_write(s, val);
        break;
    case R_SCONFIG:
        if (!(ls_reg(s, R_SCONFIG) & SCONFIG_SLVENA) &&
            (val & SCONFIG_SLVENA)) {
            g_autofree char *path = object_get_canonical_path(OBJECT(s));
            qemu_log_mask(LOG_UNIMP,
                          "%s: target/slave mode is not implemented; "
                          "only controller mode is emulated\n", path);
        }
        ls_set_reg(s, R_SCONFIG, val);
        ls_update_irq(s);
        break;
    case R_SDMACTRL:
        ls_set_reg(s, R_SDMACTRL, val);
        break;
    case R_SDATACTRL:
        ls_sdatactrl_write(s, val);
        break;
    case R_TIMINGR0:
    case R_TIMINGR1:
    case R_TIMINGR2:
    case R_CCCMASK:
    case R_ERRWARNMASK:
        ls_set_reg(s, offset, val);
        break;
    case R_CR:
        ls_control_word(s, val);
        break;
    case R_TDR:
        ls_tdr_push(s, val);
        break;
    case R_DEVR1:
    case R_DEVR2:
    case R_DEVR3:
    case R_DEVR4:
        /* DIS is read-only; the rest is writable. */
        ls_set_reg(s, offset, val & ~BIT(31));
        break;
    case R_IER:
        ls_set_reg(s, R_IER, val);
        ls_update_irq(s);
        break;
    case R_CEVR:
        s->evr &= ~(val & EVR_LATCH_MASK);
        ls_update_irq(s);
        break;
    default:
        /* Read-only or reserved registers ignore writes. */
        break;
    }
}

static const MemoryRegionOps ls_ops = {
    .read = ls_read,
    .write = ls_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 1,
        .max_access_size = 4,
    },
};

struct LinkedsemiI3CBus {
    I3CBus parent_obj;
    LinkedsemiI3CState *controller;
};

OBJECT_DECLARE_SIMPLE_TYPE(LinkedsemiI3CBus, LINKEDSEMI_I3C_BUS)

static int ls_ibi_handle(I3CBus *bus, uint8_t addr, bool is_recv)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C_BUS(bus)->controller;

    if (!s) {
        return -1;
    }
    ls_set_reg(s, R_RIBIDATA, 0);
    ls_set_reg(s, R_RMR, (addr << 17));
    s->evr |= EVR_IBIF;
    ls_update_irq(s);
    return 0;
}

static int ls_ibi_recv(I3CBus *bus, uint8_t data)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C_BUS(bus)->controller;
    uint32_t rmr, cnt, ribi;

    if (!s) {
        return -1;
    }
    rmr = ls_reg(s, R_RMR);
    cnt = rmr & 0x7;
    ribi = ls_reg(s, R_RIBIDATA);

    ribi = (ribi << 8) | data;
    ls_set_reg(s, R_RIBIDATA, ribi);
    ls_set_reg(s, R_RMR, (rmr & ~0x7U) | MIN(cnt + 1, 4));
    return 0;
}

static int ls_ibi_finish(I3CBus *bus)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C_BUS(bus)->controller;

    if (!s) {
        return -1;
    }
    ls_update_irq(s);
    return 0;
}

static void ls_bus_class_init(ObjectClass *klass, void *data)
{
    I3CBusClass *bc = I3C_BUS_CLASS(klass);

    bc->ibi_handle = ls_ibi_handle;
    bc->ibi_recv = ls_ibi_recv;
    bc->ibi_finish = ls_ibi_finish;
}

I3CBus *linkedsemi_i3c_bus_create(DeviceState *parent, const char *name)
{
    return i3c_init_bus_type(TYPE_LINKEDSEMI_I3C_BUS, parent, name);
}

static void ls_reset_regs(LinkedsemiI3CState *s)
{
    memset(s->regs, 0, sizeof(s->regs));
    ls_set_reg(s, R_SCONFIG, 0x002f0000);     /* BAMATCH = 0x2f */
    ls_set_reg(s, R_SDMACTRL, 0x10);           /* DMAWIDTH = 1 */
    ls_set_reg(s, R_SDATACTRL, BIT(31) | (3 << 4));
    ls_set_reg(s, R_TIMINGR0, 0x04080101);
    ls_set_reg(s, R_TIMINGR1, 0x000f0020);
    ls_set_reg(s, R_CCCMASK, 0x7f);
    ls_set_reg(s, R_ERRWARNMASK, 0x0f3f);
}

static void ls_reset_hold(Object *obj)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C(obj);

    ls_reset_regs(s);
    ls_flush_fifos(s);
    s->evr = 0;
    s->sr = 0;
    s->msg_mid = 0;
    s->cur_cr = 0;
    s->xfer_count = 0;
    s->remaining = 0;
    s->addr = 0;
    s->is_read = false;
    s->is_i2c = false;
    s->frame_open = false;
    s->ctrl_pending = false;
    s->abort_read = false;
    s->state = LS_I3C_IDLE;
    s->daa_targets = 0;

    /* Drop a line that may have been asserted before the reset. */
    ls_update_irq(s);
}

static void ls_realize(DeviceState *dev, Error **errp)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C(dev);
    g_autofree char *mr_name = g_strdup_printf(TYPE_LINKEDSEMI_I3C ".%u",
                                               s->device_id);
    g_autofree char *bus_name = g_strdup_printf("i3c.%u", s->device_id);

    sysbus_init_irq(SYS_BUS_DEVICE(dev), &s->irq);
    memory_region_init_io(&s->mr, OBJECT(s), &ls_ops, s, mr_name, 0x1000);
    sysbus_init_mmio(SYS_BUS_DEVICE(dev), &s->mr);

    fifo8_create(&s->tx_fifo, LS_I3C_FIFO_DEPTH);
    fifo8_create(&s->rx_fifo, LS_I3C_FIFO_DEPTH);
    fifo32_create(&s->status_fifo, 8);

    if (s->i3c_bus) {
        s->bus = s->i3c_bus;
    } else {
        s->bus = linkedsemi_i3c_bus_create(DEVICE(s), bus_name);
    }
    LINKEDSEMI_I3C_BUS(s->bus)->controller = s;

    ls_reset_regs(s);
}

static void ls_unrealize(DeviceState *dev)
{
    LinkedsemiI3CState *s = LINKEDSEMI_I3C(dev);

    if (s->bus && LINKEDSEMI_I3C_BUS(s->bus)->controller == s) {
        LINKEDSEMI_I3C_BUS(s->bus)->controller = NULL;
    }
}

DeviceState *linkedsemi_i3c_create(hwaddr addr, qemu_irq irq, I3CBus *bus,
                                   uint8_t device_id)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_I3C);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    qdev_prop_set_uint8(dev, "device-id", device_id);
    if (bus) {
        object_property_set_link(OBJECT(dev), "i3c-bus", OBJECT(bus),
                                 &error_fatal);
    }
    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

static Property ls_props[] = {
    DEFINE_PROP_UINT8("device-id", LinkedsemiI3CState, device_id, 0),
    DEFINE_PROP_LINK("i3c-bus", LinkedsemiI3CState, i3c_bus,
                     TYPE_LINKEDSEMI_I3C_BUS, I3CBus *),
    DEFINE_PROP_END_OF_LIST(),
};

static const VMStateDescription vmstate_ls_i3c = {
    .name = TYPE_LINKEDSEMI_I3C,
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32_ARRAY(regs, LinkedsemiI3CState, LS_I3C_NR_REGS),
        VMSTATE_UINT32(evr, LinkedsemiI3CState),
        VMSTATE_UINT32(sr, LinkedsemiI3CState),
        VMSTATE_UINT32(msg_mid, LinkedsemiI3CState),
        VMSTATE_UINT32(cur_cr, LinkedsemiI3CState),
        VMSTATE_UINT32(xfer_count, LinkedsemiI3CState),
        VMSTATE_UINT16(remaining, LinkedsemiI3CState),
        VMSTATE_UINT8(addr, LinkedsemiI3CState),
        VMSTATE_BOOL(is_read, LinkedsemiI3CState),
        VMSTATE_BOOL(is_i2c, LinkedsemiI3CState),
        VMSTATE_BOOL(frame_open, LinkedsemiI3CState),
        VMSTATE_BOOL(ctrl_pending, LinkedsemiI3CState),
        VMSTATE_BOOL(abort_read, LinkedsemiI3CState),
        VMSTATE_UINT32(daa_targets, LinkedsemiI3CState),
        VMSTATE_END_OF_LIST(),
    },
};

static void ls_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    ResettableClass *rc = RESETTABLE_CLASS(klass);

    dc->realize = ls_realize;
    dc->unrealize = ls_unrealize;
    dc->vmsd = &vmstate_ls_i3c;
    dc->desc = "Linkedsemi I3C SDR-only controller";
    rc->phases.hold = ls_reset_hold;
    device_class_set_props(dc, ls_props);
    set_bit(DEVICE_CATEGORY_MISC, dc->categories);
}

static const TypeInfo ls_types[] = {
    {
        .name = TYPE_LINKEDSEMI_I3C,
        .parent = TYPE_SYS_BUS_DEVICE,
        .instance_size = sizeof(LinkedsemiI3CState),
        .class_init = ls_class_init,
    },
    {
        .name = TYPE_LINKEDSEMI_I3C_BUS,
        .parent = TYPE_I3C_BUS,
        .instance_size = sizeof(LinkedsemiI3CBus),
        .class_init = ls_bus_class_init,
    },
};

DEFINE_TYPES(ls_types)

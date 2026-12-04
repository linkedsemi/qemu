/*
 * Linkedsemi I2C controller emulation.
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
#include "qapi/error.h"
#include "qemu/bitops.h"
#include "qemu/log.h"
#include "qemu/main-loop.h"
#include "qemu/module.h"
#include "hw/qdev-properties.h"
#include "hw/irq.h"
#include "migration/vmstate.h"
#include "hw/i2c/linkedsemi_i2c.h"

#define TYPE_LINKEDSEMI_I2C_SLAVE "linkedsemi-i2c-slave"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiI2CSlave, LINKEDSEMI_I2C_SLAVE)

/*
 * Progress of a 10-bit address in the current target transaction:
 *
 *   NONE -- header match --------------------> WAIT_LOW
 *   WAIT_LOW -- low byte accepted -----------> MATCHED
 *            `- low byte rejected -----------> NONE
 *   MATCHED -- STOP / reset -----------------> NONE
 *
 * A repeated START does not rescan the bus, so MATCHED also tells the
 * event handler that the repeated address phase is a 10-bit header.
 */
typedef enum LinkedSemiI2CAddr10State {
    LS_I2C_ADDR10_NONE,     /* 7-bit address, or no address in this transaction */
    LS_I2C_ADDR10_WAIT_LOW, /* header matched, low address byte pending */
    LS_I2C_ADDR10_MATCHED,  /* header + low address byte accepted */
} LinkedSemiI2CAddr10State;

struct LinkedSemiI2CSlave {
    I2CSlave parent_obj;

    /* Borrowed reference to the controller owning this endpoint. */
    LinkedSemiI2CState *controller;
    /*
     * Address byte decoded for the current transaction: the 7-bit address,
     * 0 for general call, or the 11110 A9 A8 header of a 10-bit address.
     * It survives a repeated START, which does not rescan the bus.
     */
    uint8_t match_code;
    LinkedSemiI2CAddr10State addr10_state;
};

/* --------------------------------------------------------------------- */
/* FIFO helpers                                                          */
/* --------------------------------------------------------------------- */

static void ls_i2c_fifo_reset(LinkedSemiI2CFifo *f)
{
    f->head = 0;
    f->level = 0;
}

static bool ls_i2c_fifo_push(LinkedSemiI2CFifo *f, uint8_t data)
{
    if (f->level >= LINKEDSEMI_I2C_FIFO_DEPTH) {
        return false;
    }
    f->buf[(f->head + f->level) % LINKEDSEMI_I2C_FIFO_DEPTH] = data;
    f->level++;
    return true;
}

static bool ls_i2c_fifo_pop(LinkedSemiI2CFifo *f, uint8_t *data)
{
    if (f->level == 0) {
        return false;
    }
    *data = f->buf[f->head];
    f->head = (f->head + 1) % LINKEDSEMI_I2C_FIFO_DEPTH;
    f->level--;
    return true;
}

/* Inspect the next byte without removing it (see the NACK path). */
static bool ls_i2c_fifo_peek(const LinkedSemiI2CFifo *f, uint8_t *data)
{
    if (f->level == 0) {
        return false;
    }
    *data = f->buf[f->head];
    return true;
}

static bool ls_i2c_fifo_full(const LinkedSemiI2CFifo *f)
{
    return f->level >= LINKEDSEMI_I2C_FIFO_DEPTH;
}

/* --------------------------------------------------------------------- */
/* SMBus PEC                                                             */
/* --------------------------------------------------------------------- */

/*
 * SMBus PEC: CRC-8 with polynomial x^8 + x^2 + x + 1 (0x07), initial
 * value 0.  It covers every byte of the message: the address byte(s)
 * (including the R/W bit) followed by all data bytes, but not the PEC
 * byte itself.
 */
static uint8_t ls_i2c_pec_crc8(uint8_t crc, uint8_t data)
{
    int i;

    crc ^= data;
    for (i = 0; i < 8; i++) {
        crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07)
                           : (uint8_t)(crc << 1);
    }
    return crc;
}

static void ls_i2c_pec_update(LinkedSemiI2CState *s, uint8_t data)
{
    s->pec_crc = ls_i2c_pec_crc8(s->pec_crc, data);
}

/*
 * A PEC byte participates in the transfer only in a non-reloaded window.
 * RELOAD windows keep the request bit (a later window may still use it),
 * but carry no PEC byte, as required by the reference manual.
 */
static bool ls_i2c_pec_requested(LinkedSemiI2CState *s)
{
    return (s->cr1 & CR1_PECEN) && (s->cr2 & CR2_PECBYTE) &&
           !(s->cr2 & CR2_RELOAD);
}

/*
 * Arm one NBYTES window.  When PEC is active NBYTES includes the PEC byte,
 * so the number of bytes exchanged with the FIFO is NBYTES - 1.
 */
static void ls_i2c_window_start(LinkedSemiI2CState *s, uint32_t nbytes)
{
    s->pec_active = nbytes > 0 && ls_i2c_pec_requested(s);
    s->xfer_remaining = nbytes - (s->pec_active ? 1 : 0);
}

/*
 * Slave-side PEC: valid only when hardware byte control is enabled
 * (CR1.SBC=1) and the window is not reloaded, as on hardware.  The last
 * byte of the NBYTES window is the PEC.
 */
static bool ls_i2c_slave_pec_requested(LinkedSemiI2CState *s)
{
    return (s->cr1 & CR1_SBC) && ls_i2c_pec_requested(s);
}

static void ls_i2c_slave_pec_update(LinkedSemiI2CState *s, uint8_t data)
{
    s->slave_pec_crc = ls_i2c_pec_crc8(s->slave_pec_crc, data);
}

/* --------------------------------------------------------------------- */
/* Interrupt / status helpers                                            */
/* --------------------------------------------------------------------- */

static void ls_i2c_update_irq(LinkedSemiI2CState *s)
{
    qemu_set_irq(s->irq, (s->rif & s->ivs & LINKEDSEMI_I2C_IRQ_MASK) != 0);
}

/*
 * Latch one of the event flags of SR.  The manual places the masked
 * interrupt flags (RIF/IER/IVS/IFM/ICR) at the same bit positions as the
 * corresponding SR flags, so a single value serves both registers.  The
 * mask drops the SR fields that have no interrupt bit: BUSY (15), DIR
 * (16), ADDCODE (23:17) and the FIFO levels (31:24).
 */
static void ls_i2c_latch_event(LinkedSemiI2CState *s, uint32_t bits)
{
    s->sr |= bits;
    s->rif |= bits & LINKEDSEMI_I2C_IRQ_MASK;
    ls_i2c_update_irq(s);
}

static void ls_i2c_clear_sr(LinkedSemiI2CState *s, uint32_t bits)
{
    s->sr &= ~bits;
}

/*
 * TXE is a FIFO threshold event, not the single-byte "TXDR empty" flag:
 * it asserts while the number of free slots exceeds CR1.TXFTH (the manual
 * calls TXFTH "the threshold that triggers TXE").  At the reset value 0
 * this reduces to "the FIFO has room", which is what the drivers expect;
 * a larger threshold asks software or DMA to refill in bursts.
 *
 * With PE=0 the transmitter reports an empty FIFO, as on hardware.
 */
static bool ls_i2c_txe_asserted(LinkedSemiI2CState *s)
{
    unsigned free = LINKEDSEMI_I2C_FIFO_DEPTH - s->tx_fifo.level;
    unsigned th = (s->cr1 & CR1_TXFTH_MASK) >> CR1_TXFTH_SHIFT;

    return !(s->cr1 & CR1_PE) || free > th;
}

/* RXNE is the mirror image: asserted while RXFLV exceeds CR1.RXFTH. */
static bool ls_i2c_rxne_asserted(LinkedSemiI2CState *s)
{
    unsigned th = (s->cr1 & CR1_RXFTH_MASK) >> CR1_RXFTH_SHIFT;

    return (s->cr1 & CR1_PE) && s->rx_fifo.level > th;
}

/*
 * Recompute the dynamic TXE/RXNE interrupt flags.  Both are level
 * sensitive: while the FIFO condition holds the raw flag stays set, even
 * if software cleared it through ICR.  The reference driver clears TXE in
 * its ISR and then services exactly one byte, relying on the flag being
 * re-asserted after the next FIFO movement; an edge-only model would
 * stall the transfer after the first byte.
 *
 * Clearing ICR does not itself recompute the flags, so software sees the
 * clear until the next TXDR/RXDR access or FIFO operation.
 */
static void ls_i2c_update_txe_rxne(LinkedSemiI2CState *s)
{
    bool txe;
    bool rxne;

    if (!(s->cr1 & CR1_PE)) {
        /* PE=0 reports TXE=1 but keeps the raw interrupt flag clear. */
        return;
    }

    txe = ls_i2c_txe_asserted(s);
    rxne = ls_i2c_rxne_asserted(s);

    if (txe) {
        s->rif |= IRQ_TXE;
    } else {
        s->rif &= ~IRQ_TXE;
    }
    if (rxne) {
        s->rif |= IRQ_RXNE;
    } else {
        s->rif &= ~IRQ_RXNE;
    }
    ls_i2c_update_irq(s);
}

/* --------------------------------------------------------------------- */
/* Master state machine                                                  */
/* --------------------------------------------------------------------- */

static void ls_i2c_master_run(LinkedSemiI2CState *s);

static void ls_i2c_release_bus(LinkedSemiI2CState *s, bool end_transfer)
{
    if (end_transfer && s->bus_owned) {
        i2c_end_transfer(s->bus);
    }
    s->bus_owned = false;
    if (s->bus_queued) {
        i2c_bus_release(s->bus);
        s->bus_queued = false;
    }
}

/*
 * Finish the current NBYTES window.  RELOAD keeps the bus and asks for a
 * new window through TCR; otherwise TC is raised and either a STOP is
 * generated (AUTOEND) or the controller waits for a software START/STOP.
 */
static void ls_i2c_window_done(LinkedSemiI2CState *s)
{
    s->xfer_paused = false;

    if (s->cr2 & CR2_RELOAD) {
        s->master_phase = LS_I2C_WAIT_TCR;
        ls_i2c_latch_event(s, SR_TCR);
        return;
    }

    ls_i2c_latch_event(s, SR_TC);
    if (s->cr2 & CR2_AUTOEND) {
        s->master_phase = LS_I2C_STOP;
        ls_i2c_release_bus(s, true);
        s->pec_active = false;
        s->cr2 &= ~(CR2_START | CR2_STOP | CR2_PECBYTE);
        s->master_phase = LS_I2C_IDLE;
        ls_i2c_latch_event(s, SR_STOPF);
    } else {
        s->master_phase = LS_I2C_WAIT_TC;
    }
    ls_i2c_update_txe_rxne(s);
}

static void ls_i2c_master_nack_abort(LinkedSemiI2CState *s)
{
    s->cr2 &= ~CR2_START;
    s->xfer_paused = false;
    s->master_phase = LS_I2C_STOP;
    ls_i2c_latch_event(s, SR_NACKF);
    if (s->bus_owned) {
        ls_i2c_release_bus(s, true);
    } else {
        /*
         * The start never completed (address NACK).  Still end the transfer
         * so a failed general-call start does not leave the bus flagged as
         * broadcast.
         */
        i2c_end_transfer(s->bus);
    }
    s->cr2 &= ~(CR2_START | CR2_STOP | CR2_PECBYTE);
    s->master_phase = LS_I2C_IDLE;
    s->pec_active = false;
    ls_i2c_latch_event(s, SR_STOPF);
    ls_i2c_update_txe_rxne(s);
}

static void ls_i2c_master_tx_run(LinkedSemiI2CState *s)
{
    while (s->xfer_remaining) {
        uint8_t data;

        if (!ls_i2c_fifo_peek(&s->tx_fifo, &data)) {
            s->xfer_paused = true;
            ls_i2c_update_txe_rxne(s);
            return;
        }

        if (i2c_send(s->bus, data) != 0) {
            /*
             * The byte was not acknowledged and stays in the TX FIFO, as
             * on hardware: SR.TXFLV remains non-zero so the driver's STOP
             * ISR can still see it and wake up after a NACK.
             */
            ls_i2c_master_nack_abort(s);
            return;
        }
        ls_i2c_fifo_pop(&s->tx_fifo, &data);
        ls_i2c_pec_update(s, data);
        s->xfer_remaining--;
    }

    if (s->pec_active) {
        uint8_t pec = s->pec_crc;

        /*
         * The PEC byte never passes through the TX FIFO: software supplies
         * only the NBYTES - 1 data bytes, and hardware appends the
         * internally computed CRC as the last byte of the window.
         */
        if (i2c_send(s->bus, pec) != 0) {
            ls_i2c_master_nack_abort(s);
            return;
        }
        s->pec = pec;
        s->pec_active = false;
        s->cr2 &= ~CR2_PECBYTE;
    }

    ls_i2c_window_done(s);
}

static void ls_i2c_master_rx_run(LinkedSemiI2CState *s)
{
    while (s->xfer_remaining) {
        uint8_t data;

        if (ls_i2c_fifo_full(&s->rx_fifo)) {
            s->xfer_paused = true;
            ls_i2c_update_txe_rxne(s);
            return;
        }

        data = i2c_recv(s->bus);
        ls_i2c_pec_update(s, data);
        ls_i2c_fifo_push(&s->rx_fifo, data);
        s->xfer_remaining--;

        if (s->xfer_remaining == 0 && !(s->cr2 & CR2_RELOAD) &&
            !s->pec_active) {
            /* The master NACKs the last byte of the final window. */
            i2c_nack(s->bus);
        }
        ls_i2c_update_txe_rxne(s);
    }

    if (s->pec_active) {
        uint8_t received, expected;

        if (ls_i2c_fifo_full(&s->rx_fifo)) {
            s->xfer_paused = true;
            ls_i2c_update_txe_rxne(s);
            return;
        }

        /*
         * The PEC byte follows the data bytes (NBYTES includes it).  It is
         * NACKed, delivered through RXDR like on hardware, and compared
         * against the internally computed CRC.
         */
        expected = s->pec_crc;
        received = i2c_recv(s->bus);
        i2c_nack(s->bus);
        if (received != expected) {
            ls_i2c_latch_event(s, SR_PECERR);
        }
        s->pec = expected;
        ls_i2c_fifo_push(&s->rx_fifo, received);
        s->pec_active = false;
        s->cr2 &= ~CR2_PECBYTE;
        ls_i2c_update_txe_rxne(s);
    }

    ls_i2c_window_done(s);
}

static void ls_i2c_master_run(LinkedSemiI2CState *s)
{
    if (!s->bus_owned) {
        return;
    }

    if (s->master_phase == LS_I2C_MASTER_TX) {
        ls_i2c_master_tx_run(s);
    } else if (s->master_phase == LS_I2C_MASTER_RX) {
        ls_i2c_master_rx_run(s);
    }
}

/* Start the address phase on a bus this controller already owns or may take. */
static int ls_i2c_start_bus(LinkedSemiI2CState *s, int dir)
{
    uint32_t sadd = s->cr2 & CR2_SADD_MASK;
    uint8_t addr7 = (sadd >> 1) & 0x7F;
    bool recv = dir < 0 ? !!(s->cr2 & CR2_RD_WRN) : dir;
    bool first = !s->bus_owned;
    int rv;

    s->xfer_addr = sadd;
    s->xfer_10bit = !!(s->cr2 & CR2_ADD10);
    s->xfer_recv = recv;
    s->xfer_paused = false;

    /*
     * The PEC covers the whole message, including the command byte of a
     * write-then-read sequence.  Only a new transaction (not a repeated
     * START) restarts the CRC.
     */
    if (first) {
        s->pec_crc = 0;
    }

    /*
     * This controller drives the bus from here on.  Set the flag before
     * the core call: the target address match is signalled synchronously
     * from inside i2c_start_send/recv, and the endpoint uses bus_owned to
     * tell a local START from an address sent by another master.
     */
    s->bus_owned = true;

    if (s->xfer_10bit) {
        /*
         * 10-bit address: 11110 A9 A8 R/W, expressed as a 7-bit value.
         *
         * HEAD10R only applies to master receive:
         *   0: full sequence -- write header, low address byte, repeated
         *      START with the read header.
         *   1: header-only read -- repeated START with the read header and
         *      no low address byte (used for write-then-read, where the low
         *      byte was already sent by the preceding write phase).
         */
        addr7 = 0x78 | ((sadd >> 8) & 0x3);

        if (recv && (s->cr2 & CR2_HEAD10R)) {
            rv = i2c_start_recv(s->bus, addr7);
            if (rv) {
                return rv;
            }

            s->cr2 &= ~CR2_START;
            s->master_phase = LS_I2C_ADDR;
            s->sr = (s->sr & ~SR_DIR) | SR_DIR;
            ls_i2c_pec_update(s, (addr7 << 1) | 1);
            return 0;
        }

        rv = i2c_start_send(s->bus, addr7);
        if (rv) {
            return rv;
        }

        s->cr2 &= ~CR2_START;
        s->master_phase = LS_I2C_ADDR;
        s->sr = (s->sr & ~SR_DIR) | (recv ? SR_DIR : 0);
        ls_i2c_pec_update(s, (addr7 << 1) | 0);

        if (i2c_send(s->bus, sadd & 0xFF) != 0) {
            return -1;
        }
        ls_i2c_pec_update(s, sadd & 0xFF);
        if (recv && i2c_start_recv(s->bus, addr7) != 0) {
            return -1;
        }
        if (recv) {
            ls_i2c_pec_update(s, (addr7 << 1) | 1);
        }
        return 0;
    }

    rv = recv ? i2c_start_recv(s->bus, addr7) : i2c_start_send(s->bus, addr7);
    if (rv) {
        return rv;
    }

    s->cr2 &= ~CR2_START;
    s->master_phase = LS_I2C_ADDR;
    s->sr = (s->sr & ~SR_DIR) | (recv ? SR_DIR : 0);
    ls_i2c_pec_update(s, (addr7 << 1) | (recv ? 1 : 0));

    return 0;
}

static void ls_i2c_master_bh(void *opaque);

static void ls_i2c_master_begin(LinkedSemiI2CState *s, bool quick)
{
    bool recv;
    int rv;

    if (quick) {
        recv = (s->cr2 & CR2_QUICK_MASK) == CR2_QUICK_RD;
    } else {
        recv = !!(s->cr2 & CR2_RD_WRN);
    }

    if (!s->bus_owned && !s->bus_queued && i2c_bus_busy(s->bus)) {
        s->master_phase = LS_I2C_WAIT_BUS;
        s->bus_queued = true;
        s->xfer_quick = quick;
        i2c_bus_master(s->bus, s->master_bh);
        i2c_schedule_pending_master(s->bus);
        return;
    }

    rv = ls_i2c_start_bus(s, quick ? recv : -1);
    if (rv) {
        ls_i2c_master_nack_abort(s);
        return;
    }

    if (quick) {
        s->master_phase = LS_I2C_STOP;
        s->cr2 &= ~(CR2_START | CR2_STOP);
        if (recv) {
            uint8_t data = i2c_recv(s->bus);
            ls_i2c_fifo_push(&s->rx_fifo, data);
            i2c_nack(s->bus);
        }
        ls_i2c_release_bus(s, true);
        s->master_phase = LS_I2C_IDLE;
        ls_i2c_latch_event(s, SR_STOPF);
        ls_i2c_update_txe_rxne(s);
        return;
    }

    if (!s->xfer_remaining && !s->pec_active) {
        ls_i2c_window_done(s);
        return;
    }

    s->master_phase = recv ? LS_I2C_MASTER_RX : LS_I2C_MASTER_TX;
    ls_i2c_update_txe_rxne(s);
    ls_i2c_master_run(s);
}

static void ls_i2c_master_bh(void *opaque)
{
    LinkedSemiI2CState *s = opaque;

    if (s->master_phase != LS_I2C_WAIT_BUS) {
        ls_i2c_release_bus(s, false);
        return;
    }

    s->master_phase = LS_I2C_IDLE;
    ls_i2c_master_begin(s, s->xfer_quick);
}

static void ls_i2c_master_request_stop(LinkedSemiI2CState *s)
{
    if (!s->bus_owned && !s->bus_queued) {
        s->pec_active = false;
        s->cr2 &= ~(CR2_START | CR2_STOP | CR2_PECBYTE);
        return;
    }

    s->cr2 &= ~(CR2_START | CR2_STOP | CR2_PECBYTE);
    s->pec_active = false;
    s->xfer_paused = false;
    s->master_phase = LS_I2C_STOP;
    ls_i2c_release_bus(s, true);
    s->master_phase = LS_I2C_IDLE;
    ls_i2c_latch_event(s, SR_STOPF);
    ls_i2c_update_txe_rxne(s);
}

/* --------------------------------------------------------------------- */
/* Target endpoint (internal I2CSlave)                                   */
/* --------------------------------------------------------------------- */

static bool ls_i2c_oar2_match(LinkedSemiI2CState *s, uint8_t addr7,
                              uint8_t *addcode)
{
    unsigned mask = (s->oar2 >> OAR2_OA2MSK_SHIFT) & 0x7;
    uint8_t oa2 = (s->oar2 >> 1) & 0x7F;

    if (!(s->oar2 & OAR2_OA2EN)) {
        return false;
    }

    if (mask == 0) {
        if (addr7 == oa2) {
            *addcode = addr7;
            return true;
        }
        return false;
    }

    /* Reserved address ranges are never acknowledged through a mask. */
    if ((addr7 & 0x78) == 0x00 || (addr7 & 0x78) == 0x78) {
        return false;
    }

    if (mask == 7 || ((addr7 >> mask) == (oa2 >> mask))) {
        *addcode = addr7;
        return true;
    }
    return false;
}

static bool ls_i2c_slave_match_and_add(I2CSlave *cand, uint8_t address,
                                       bool broadcast, I2CNodeList *devs)
{
    LinkedSemiI2CSlave *sl = LINKEDSEMI_I2C_SLAVE(cand);
    LinkedSemiI2CState *s = sl->controller;
    uint8_t addcode = 0;
    bool match = false;
    I2CNode *node;

    if (!s || !(s->cr1 & CR1_PE)) {
        return false;
    }

    sl->addr10_state = LS_I2C_ADDR10_NONE;

    /*
     * The hardware has a single I2C state machine: while this controller
     * drives the bus its target address comparator is inactive, so it does
     * not acknowledge its own address.  QEMU delivers every START to all
     * endpoints on the bus, including this controller's own endpoint, so
     * refuse the match here; the master then sees a NACK, as on hardware.
     */
    if (s->bus_owned) {
        return false;
    }

    if (broadcast) {
        /* General call: only accepted when GCEN is set. */
        if (!(s->cr1 & CR1_GCEN)) {
            return false;
        }
        match = true;
        addcode = 0;
    } else {
        if ((s->oar1 & OAR1_OA1EN) && (s->oar1 & OAR1_OA1MODE)) {
            /* 10-bit: match the complete 11110 A9 A8 header (0x78..0x7B). */
            if (address == (0x78 | ((s->oar1 >> 8) & 0x3))) {
                sl->addr10_state = LS_I2C_ADDR10_WAIT_LOW;
                match = true;
                addcode = address;
            }
        } else if ((s->oar1 & OAR1_OA1EN) &&
                   (((s->oar1 >> 1) & 0x7F) == address)) {
            match = true;
            addcode = address;
        }

        if (!match) {
            match = ls_i2c_oar2_match(s, address, &addcode);
        }
    }

    if (!match) {
        return false;
    }

    node = g_new(I2CNode, 1);
    node->elt = cand;
    QLIST_INSERT_HEAD(devs, node, next);

    sl->match_code = addcode;
    return true;
}

/* Addressed by another master; the direction is that master's. */
static bool ls_i2c_slave_selected(const LinkedSemiI2CState *s)
{
    return s->slave_phase != LS_I2C_SLAVE_IDLE;
}

static bool ls_i2c_slave_reads(const LinkedSemiI2CState *s)
{
    return s->slave_phase == LS_I2C_SLAVE_TX;
}

static int ls_i2c_slave_event(I2CSlave *cand, enum i2c_event event)
{
    LinkedSemiI2CSlave *sl = LINKEDSEMI_I2C_SLAVE(cand);
    LinkedSemiI2CState *s = sl->controller;

    if (!s) {
        return 0;
    }

    switch (event) {
    case I2C_START_SEND:
    case I2C_START_RECV: {
        /* A repeated START keeps the SMBus PEC running over both phases. */
        bool repeated = ls_i2c_slave_selected(s);
        bool read = (event == I2C_START_RECV);

        s->slave_phase = read ? LS_I2C_SLAVE_TX : LS_I2C_SLAVE_RX;
        /*
         * Addressed as a target by another master: hardware clears a
         * pending PEC request and a pending NACK on the address match.
         */
        s->cr2 &= ~(CR2_PECBYTE | CR2_NACK);
        s->pec_active = false;

        /*
         * The PEC covers the address byte(s) (including R/W) of every
         * phase.  Only a new transaction restarts the CRC.
         */
        if (!repeated) {
            s->slave_pec_crc = 0;
        }
        ls_i2c_slave_pec_update(s, (sl->match_code << 1) | read);

        /*
         * With SBC=1 the NBYTES window starts at the address match.
         */
        if (s->cr1 & CR1_SBC) {
            s->slave_remaining = (s->cr2 & CR2_NBYTES_MASK) >>
                                 CR2_NBYTES_SHIFT;
        } else {
            s->slave_remaining = 0;
        }

        /* A 10-bit header is reported once the low byte is accepted. */
        if (sl->addr10_state != LS_I2C_ADDR10_WAIT_LOW) {
            s->sr &= ~(SR_DIR | SR_ADDCODE_MASK);
            s->sr |= read ? SR_DIR : 0;
            s->sr |= ((uint32_t)sl->match_code << SR_ADDCODE_SHIFT) &
                     SR_ADDCODE_MASK;
            ls_i2c_latch_event(s, SR_ADDR);
        }
        break;
    }

    case I2C_FINISH:
        if (ls_i2c_slave_selected(s)) {
            s->slave_phase = LS_I2C_SLAVE_IDLE;
            /* STOP received from the master drops any pending request. */
            s->cr2 &= ~(CR2_PECBYTE | CR2_NACK);
            s->slave_remaining = 0;
            ls_i2c_latch_event(s, SR_STOPF);
        }
        sl->addr10_state = LS_I2C_ADDR10_NONE;
        break;

    case I2C_NACK:
        /* The master NACKed the last transmitted byte: normal end of read. */
        break;

    default:
        break;
    }

    return 0;
}

/* End of an SBC window: RELOAD asks for a new NBYTES, otherwise TC. */
static void ls_i2c_slave_window_done(LinkedSemiI2CState *s)
{
    s->slave_remaining = 0;
    if (s->cr2 & CR2_RELOAD) {
        ls_i2c_latch_event(s, SR_TCR);
    } else {
        ls_i2c_latch_event(s, SR_TC);
    }
}

/*
 * Target receiver overrun: RX FIFO full when a byte arrives.  The manual
 * defines OVR only for NOSTRETCH=1, where the byte is lost and NACKed.
 * With NOSTRETCH=0 hardware would stretch SCL until RXDR is read, which
 * the synchronous QEMU core cannot do, so the byte is refused instead of
 * held; no error flag is raised in that case.
 */
static int ls_i2c_slave_rx_overrun(LinkedSemiI2CState *s)
{
    if (s->cr1 & CR1_NOSTRETCH) {
        ls_i2c_latch_event(s, SR_OVR);
    }
    return 1;
}

static int ls_i2c_slave_send(I2CSlave *cand, uint8_t data)
{
    LinkedSemiI2CSlave *sl = LINKEDSEMI_I2C_SLAVE(cand);
    LinkedSemiI2CState *s = sl->controller;
    bool sbc;

    if (!s || !(s->cr1 & CR1_PE)) {
        return 1;
    }

    if (sl->addr10_state == LS_I2C_ADDR10_WAIT_LOW) {
        /*
         * Second byte of a 10-bit address.  Only A9/A8 could be checked
         * against the header byte; the full 10-bit match requires the low
         * byte to equal OA1[7:0] as well, otherwise NACK it and drop the
         * address.  ADDCODE reports the header (11110 A9 A8), not the low
         * address byte; the Linux target driver matches it as
         * 0x78 | (addr >> 8).
         */
        if (data != (s->oar1 & 0xFF)) {
            sl->addr10_state = LS_I2C_ADDR10_NONE;
            return 1;
        }

        sl->addr10_state = LS_I2C_ADDR10_MATCHED;

        ls_i2c_slave_pec_update(s, data);
        /* ADDCODE reports the header (11110 A9 A8), not the low byte. */
        s->sr &= ~(SR_DIR | SR_ADDCODE_MASK);
        s->sr |= ((uint32_t)sl->match_code << SR_ADDCODE_SHIFT) &
                 SR_ADDCODE_MASK;
        ls_i2c_latch_event(s, SR_ADDR);
        return 0;
    }

    /*
     * Target-mode NACK: software sets CR2.NACK to reject the next byte it
     * receives (the target driver does this from the address or RXNE
     * interrupt when the application refuses the transfer).  The byte is
     * not stored and the bit self-clears once the NACK has been sent.
     */
    if (s->cr2 & CR2_NACK) {
        s->cr2 &= ~CR2_NACK;
        ls_i2c_latch_event(s, SR_NACKF);
        return 1;
    }

    sbc = ls_i2c_slave_selected(s) && (s->cr1 & CR1_SBC);

    /*
     * Slave receiver, SMBus PEC: the last byte of the SBC window is the
     * PEC.  Compare it against the internally computed CRC and NACK it on
     * a mismatch, as hardware does.
     */
    if (sbc && s->slave_remaining == 1 &&
        ls_i2c_slave_pec_requested(s)) {
        bool bad = data != s->slave_pec_crc;

        s->pec = s->slave_pec_crc;
        s->cr2 &= ~CR2_PECBYTE;
        if (ls_i2c_fifo_full(&s->rx_fifo)) {
            return ls_i2c_slave_rx_overrun(s);
        }
        /* The received PEC is delivered through RXDR like data. */
        ls_i2c_fifo_push(&s->rx_fifo, data);
        if (bad) {
            ls_i2c_latch_event(s, SR_PECERR);
        }
        ls_i2c_slave_window_done(s);
        ls_i2c_update_txe_rxne(s);
        return bad ? 1 : 0;
    }

    if (ls_i2c_fifo_full(&s->rx_fifo)) {
        return ls_i2c_slave_rx_overrun(s);
    }

    ls_i2c_slave_pec_update(s, data);
    ls_i2c_fifo_push(&s->rx_fifo, data);
    if (sbc && s->slave_remaining) {
        s->slave_remaining--;
        if (s->slave_remaining == 0) {
            ls_i2c_slave_window_done(s);
        }
    }
    ls_i2c_update_txe_rxne(s);
    return 0;
}

static uint8_t ls_i2c_slave_recv(I2CSlave *cand)
{
    LinkedSemiI2CSlave *sl = LINKEDSEMI_I2C_SLAVE(cand);
    LinkedSemiI2CState *s = sl->controller;
    uint8_t data = 0xFF;
    bool sbc;

    if (!s || !(s->cr1 & CR1_PE)) {
        return 0xFF;
    }

    sbc = ls_i2c_slave_selected(s) && (s->cr1 & CR1_SBC);

    /* Slave transmitter, SMBus PEC: hardware sources the last byte. */
    if (sbc && s->slave_remaining == 1 &&
        ls_i2c_slave_pec_requested(s)) {
        data = s->slave_pec_crc;
        s->pec = data;
        s->cr2 &= ~CR2_PECBYTE;
        ls_i2c_slave_window_done(s);
        ls_i2c_update_txe_rxne(s);
        return data;
    }

    if (ls_i2c_fifo_pop(&s->tx_fifo, &data)) {
        ls_i2c_slave_pec_update(s, data);
        if (sbc && s->slave_remaining) {
            s->slave_remaining--;
            if (s->slave_remaining == 0) {
                ls_i2c_slave_window_done(s);
            }
        }
        ls_i2c_update_txe_rxne(s);
    } else {
        /* Underrun: the bus returns 0xFF. */
        ls_i2c_update_txe_rxne(s);
    }
    return data;
}

static void linkedsemi_i2c_slave_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    I2CSlaveClass *sc = I2C_SLAVE_CLASS(klass);

    dc->user_creatable = false;
    sc->match_and_add = ls_i2c_slave_match_and_add;
    sc->event = ls_i2c_slave_event;
    sc->send = ls_i2c_slave_send;
    sc->recv = ls_i2c_slave_recv;
}

/* --------------------------------------------------------------------- */
/* Register access                                                       */
/* --------------------------------------------------------------------- */

static uint32_t ls_i2c_stat_read(LinkedSemiI2CState *s)
{
    uint32_t fsm;
    uint32_t oe = 0;

    if (s->slave_phase != LS_I2C_SLAVE_IDLE) {
        /* An external master is addressing us: report the target FSM. */
        switch (s->slave_phase) {
        case LS_I2C_SLAVE_RX:
        case LS_I2C_SLAVE_TX:
            fsm = 13;
            break;
        default:
            fsm = 0;
            break;
        }
    } else {
        switch (s->master_phase) {
        case LS_I2C_WAIT_BUS:
            fsm = 1;
            break;
        case LS_I2C_ADDR:
            fsm = s->xfer_10bit ? 4 : 3;
            break;
        case LS_I2C_MASTER_TX:
        case LS_I2C_MASTER_RX:
            fsm = 5;
            break;
        case LS_I2C_WAIT_TC:
        case LS_I2C_WAIT_TCR:
            fsm = 7;
            break;
        case LS_I2C_STOP:
            fsm = 9;
            break;
        case LS_I2C_IDLE:
        default:
            fsm = 0;
            break;
        }
    }

    if (s->bus_owned || ls_i2c_slave_selected(s)) {
        oe |= (1u << 6);        /* SCL_OE */
    }
    if ((s->bus_owned && !s->xfer_recv) || ls_i2c_slave_reads(s)) {
        oe |= (1u << 5);        /* SDA_OE */
    }

    return fsm | oe;
}

static uint32_t ls_i2c_rxdr_read(LinkedSemiI2CState *s)
{
    uint8_t data = 0;

    if (!ls_i2c_fifo_pop(&s->rx_fifo, &data)) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: RXDR read with empty RX FIFO\n", TYPE_LINKEDSEMI_I2C);
        return 0;
    }

    ls_i2c_update_txe_rxne(s);

    /* Resume a master reception paused on a full RX FIFO. */
    if (s->bus_owned && s->master_phase == LS_I2C_MASTER_RX && s->xfer_paused) {
        s->xfer_paused = false;
        ls_i2c_master_run(s);
    }

    return data;
}

static void ls_i2c_soft_reset(LinkedSemiI2CState *s)
{
    if (s->bus_owned || s->bus_queued) {
        ls_i2c_release_bus(s, s->bus_owned);
    }

    ls_i2c_fifo_reset(&s->tx_fifo);
    ls_i2c_fifo_reset(&s->rx_fifo);
    s->sr = 0;
    s->rif = 0;
    s->cr2 &= ~(CR2_START | CR2_STOP | CR2_NACK | CR2_PECBYTE);
    s->master_phase = LS_I2C_IDLE;
    s->slave_phase = LS_I2C_SLAVE_IDLE;
    if (s->slave) {
        LinkedSemiI2CSlave *sl = LINKEDSEMI_I2C_SLAVE(s->slave);

        sl->addr10_state = LS_I2C_ADDR10_NONE;
    }
    s->xfer_paused = false;
    s->xfer_remaining = 0;
    s->pec = 0;
    s->pec_crc = 0;
    s->pec_active = false;
    s->slave_remaining = 0;
    s->slave_pec_crc = 0;
    ls_i2c_update_irq(s);
}

static uint64_t linkedsemi_i2c_read(void *opaque, hwaddr addr, unsigned size)
{
    LinkedSemiI2CState *s = opaque;
    uint32_t v;
    unsigned byte = addr & 3;

    if (addr >= LINKEDSEMI_I2C_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: read beyond register file at 0x%" HWADDR_PRIx "\n",
                      TYPE_LINKEDSEMI_I2C, addr);
        return 0;
    }

    if (byte + size > 4) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: read crosses register boundary at 0x%" HWADDR_PRIx
                      " size %u\n", TYPE_LINKEDSEMI_I2C, addr, size);
        return 0;
    }

    switch (addr & ~3u) {
    case R_CR1:
        v = s->cr1;
        break;
    case R_CR2:
        v = s->cr2;
        break;
    case R_OAR1:
        v = s->oar1;
        break;
    case R_OAR2:
        v = s->oar2;
        break;
    case R_TIMINGR:
        v = s->timingr;
        break;
    case R_TIMEOUTR:
        v = s->timeoutr;
        break;
    case R_SR: {
        bool dir;

        /* DIR describes the transfer in progress, then stays latched. */
        if (s->bus_owned) {
            dir = s->xfer_recv;
        } else if (ls_i2c_slave_selected(s)) {
            dir = ls_i2c_slave_reads(s);
        } else {
            dir = !!(s->sr & SR_DIR);
        }

        v = (s->sr & ~(SR_TXE | SR_RXNE | SR_BUSY | SR_DIR |
                       (0xFu << SR_TXFLV_SHIFT) |
                       (0xFu << SR_RXFLV_SHIFT))) |
            ((uint32_t)s->tx_fifo.level << SR_TXFLV_SHIFT) |
            ((uint32_t)s->rx_fifo.level << SR_RXFLV_SHIFT) |
            ((s->bus_owned || ls_i2c_slave_selected(s)) ? SR_BUSY : 0) |
            (dir ? SR_DIR : 0);
        if (ls_i2c_txe_asserted(s)) {
            v |= SR_TXE;
        }
        if (ls_i2c_rxne_asserted(s)) {
            v |= SR_RXNE;
        }
        break;
    }
    case R_CFR:
        v = 0;
        break;
    case R_PECR:
        v = s->pec;
        break;
    case R_RXDR:
        if (size == 4 && byte == 0) {
            return ls_i2c_rxdr_read(s);
        }
        v = ls_i2c_rxdr_read(s);
        break;
    case R_TXDR:
        v = 0;
        break;
    case R_IER:
    case R_IDR:
    case R_ICR:
        v = 0;
        break;
    case R_IVS:
        v = s->ivs & LINKEDSEMI_I2C_IRQ_MASK;
        break;
    case R_RIF:
        v = s->rif & LINKEDSEMI_I2C_IRQ_MASK;
        break;
    case R_IFM:
        v = s->rif & s->ivs & LINKEDSEMI_I2C_IRQ_MASK;
        break;
    case R_STAT:
        v = ls_i2c_stat_read(s);
        break;
    default:
        qemu_log_mask(LOG_UNIMP,
                      "%s: unimplemented register read at 0x%" HWADDR_PRIx "\n",
                      TYPE_LINKEDSEMI_I2C, addr);
        return 0;
    }

    return extract32(v, 8 * byte, 8 * size);
}

static void ls_i2c_write_cr2_low16(LinkedSemiI2CState *s, uint16_t val)
{
    /*
     * SADD/RD_WRN/ADD10/HEAD10R are frozen while the address phase or a
     * data window is active.  They may be updated between windows
     * (WAIT_TC/WAIT_TCR), which is how a repeated START switches
     * direction or target address.
     */
    bool config_locked = s->master_phase == LS_I2C_ADDR ||
                         s->master_phase == LS_I2C_MASTER_TX ||
                         s->master_phase == LS_I2C_MASTER_RX ||
                         s->master_phase == LS_I2C_WAIT_BUS;
    bool quick;
    bool start_req;
    bool stop_req;

    if (!config_locked) {
        uint16_t cfg = val & (CR2_SADD_MASK | CR2_RD_WRN |
                              CR2_ADD10 | CR2_HEAD10R);
        s->cr2 = (s->cr2 & ~0x1FFFu) | cfg;
    }

    if (val & CR2_NACK) {
        s->cr2 |= CR2_NACK;
    } else {
        s->cr2 &= ~CR2_NACK;
    }

    start_req = (val & CR2_START) && !(s->cr2 & CR2_START);
    stop_req = (val & CR2_STOP) && !(s->cr2 & CR2_STOP);
    quick = (val & CR2_START) && (val & CR2_STOP) &&
            s->master_phase == LS_I2C_IDLE;

    if (start_req) {
        s->cr2 |= CR2_START;
    }
    if (stop_req) {
        s->cr2 |= CR2_STOP;
    }

    if (start_req) {
        if (s->master_phase != LS_I2C_IDLE &&
            s->master_phase != LS_I2C_WAIT_TC && s->master_phase != LS_I2C_WAIT_TCR) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: START while a transfer is active\n",
                          TYPE_LINKEDSEMI_I2C);
            return;
        }
        /* Writing START (a new address phase) clears TC/TCR. */
        ls_i2c_clear_sr(s, SR_TC | SR_TCR);
        if (quick) {
            s->pec_active = false;
            s->xfer_remaining =
                (s->cr2 & CR2_NBYTES_MASK) >> CR2_NBYTES_SHIFT;
        } else {
            ls_i2c_window_start(s,
                                (s->cr2 & CR2_NBYTES_MASK) >>
                                CR2_NBYTES_SHIFT);
        }
        s->xfer_quick = quick;
        ls_i2c_master_begin(s, quick);
        return;
    }

    if (stop_req && !quick) {
        ls_i2c_clear_sr(s, SR_TC | SR_TCR);
        ls_i2c_master_request_stop(s);
    }
}

static void ls_i2c_write_cr2_flags(LinkedSemiI2CState *s, uint8_t val)
{
    uint32_t mask = CR2_RELOAD | CR2_AUTOEND | CR2_PECBYTE |
                    CR2_SLV_NBYTES_UPD | CR2_QUICK_MASK;
    uint32_t pending_pec = s->cr2 & CR2_PECBYTE;

    s->cr2 = (s->cr2 & ~mask) | (((uint32_t)val << 24) & mask);
    /* PECBYTE is a request bit: writing 0 does not cancel it. */
    s->cr2 |= pending_pec;
}

static void ls_i2c_write_cr2_nbytes(LinkedSemiI2CState *s, uint8_t val)
{
    /*
     * A window that ended with RELOAD=1 is waiting for NBYTES (TCR): the
     * write always continues it.  After a RELOAD=0 window (TC) the driver
     * distinguishes the two follow-ups by writing RELOAD first: RELOAD=1
     * means "continue without a new START" (burst write), while RELOAD=0
     * means the driver is about to issue a new START (repeated START for
     * the next message).  Starting the continuation on the NBYTES write
     * would make the following START arrive while a window is active and
     * desynchronise the bus.
     */
    bool continuing = s->bus_owned &&
                      (s->master_phase == LS_I2C_WAIT_TCR ||
                       (s->master_phase == LS_I2C_WAIT_TC && (s->cr2 & CR2_RELOAD)));
    bool active = s->bus_owned &&
                  (s->master_phase == LS_I2C_MASTER_TX ||
                   s->master_phase == LS_I2C_MASTER_RX);

    if (active && !continuing) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: NBYTES write during an active window\n",
                      TYPE_LINKEDSEMI_I2C);
        return;
    }

    s->cr2 = (s->cr2 & ~CR2_NBYTES_MASK) | ((uint32_t)val << 16);

    if (!val) {
        return;
    }

    /*
     * Target mode with hardware byte control: a non-zero NBYTES reloads
     * the slave window (the target driver rewrites CR2_2 per byte).
     */
    if (ls_i2c_slave_selected(s) && (s->cr1 & CR1_SBC)) {
        s->slave_remaining = val;
    }

    ls_i2c_clear_sr(s, SR_TCR);
    if (continuing) {
        ls_i2c_clear_sr(s, SR_TC);
        ls_i2c_window_start(s, val);
        s->xfer_paused = false;
        s->master_phase = s->xfer_recv ? LS_I2C_MASTER_RX : LS_I2C_MASTER_TX;
        ls_i2c_master_run(s);
    }
}

static void ls_i2c_write_cr2(LinkedSemiI2CState *s, unsigned byte,
                             unsigned size, uint32_t value)
{
    uint32_t nv = 0;

    if (size == 4 && byte == 0) {
        nv = value;
        /*
         * Apply the high bytes first: a combined write that also sets
         * START must start with the new NBYTES/RELOAD/AUTOEND values.
         */
        ls_i2c_write_cr2_flags(s, (nv >> 24) & 0xFF);
        if (nv & (CR2_START | CR2_STOP)) {
            /*
             * START/STOP in the same access take precedence over a NBYTES
             * reload: only shadow NBYTES, do not open a continuation window.
             */
            s->cr2 = (s->cr2 & ~CR2_NBYTES_MASK) |
                     (nv & CR2_NBYTES_MASK);
        } else {
            ls_i2c_write_cr2_nbytes(s, (nv >> 16) & 0xFF);
        }
        ls_i2c_write_cr2_low16(s, nv & 0xFFFF);
        return;
    }

    if (size == 2 && byte == 0) {
        ls_i2c_write_cr2_low16(s, value & 0xFFFF);
        return;
    }

    if (size == 2 && byte == 2) {
        ls_i2c_write_cr2_nbytes(s, value & 0xFF);
        ls_i2c_write_cr2_flags(s, (value >> 8) & 0xFF);
        return;
    }

    if (size == 1) {
        switch (byte) {
        case 0:
            ls_i2c_write_cr2_low16(s, value & 0xFF);
            return;
        case 1:
            if (value & 0x80) {
                s->cr2 |= CR2_NACK;
            } else {
                s->cr2 &= ~CR2_NACK;
            }
            return;
        case 2:
            ls_i2c_write_cr2_nbytes(s, value & 0xFF);
            return;
        case 3:
            ls_i2c_write_cr2_flags(s, value & 0xFF);
            return;
        }
    }

    qemu_log_mask(LOG_GUEST_ERROR,
                  "%s: unsupported CR2 access offset %u size %u\n",
                  TYPE_LINKEDSEMI_I2C, byte, size);
}

static void ls_i2c_write_cr1(LinkedSemiI2CState *s, unsigned byte,
                             unsigned size, uint32_t value)
{
    const uint32_t wmask = 0x77FFCF01u;
    const uint32_t locked = CR1_DNF_MASK | CR1_NOSTRETCH | CR1_PECEN;
    uint32_t nv = deposit32(s->cr1, 8 * byte, 8 * size, value);
    bool old_pe = s->cr1 & CR1_PE;

    nv &= wmask;

    if (old_pe) {
        /* NOSTRETCH, DNF and PECEN are only writable while PE=0. */
        nv = (nv & ~locked) | (s->cr1 & locked);

        /* SBC is frozen while the target is addressed. */
        if (ls_i2c_slave_selected(s) && !(s->sr & SR_ADDR)) {
            nv = (nv & ~CR1_SBC) | (s->cr1 & CR1_SBC);
        }
    }

    s->cr1 = nv;

    if (!old_pe && (s->cr1 & CR1_PE)) {
        ls_i2c_update_txe_rxne(s);
    } else if (old_pe && !(s->cr1 & CR1_PE)) {
        ls_i2c_soft_reset(s);
    } else {
        ls_i2c_update_txe_rxne(s);
    }
}

static void ls_i2c_write_plain(LinkedSemiI2CState *s, hwaddr reg,
                               unsigned byte, unsigned size, uint32_t value)
{
    uint32_t ins = deposit32(0, 8 * byte, 8 * size, value);

    switch (reg) {
    case R_OAR1: {
        uint32_t nv = deposit32(s->oar1, 8 * byte, 8 * size, value);

        nv &= 0x87FFu;
        if (s->oar1 & OAR1_OA1EN) {
            /* Only OA1EN may change while the address is enabled. */
            nv = (nv & OAR1_OA1EN) | (s->oar1 & ~OAR1_OA1EN);
        }
        s->oar1 = nv;
        break;
    }
    case R_OAR2: {
        uint32_t nv = deposit32(s->oar2, 8 * byte, 8 * size, value);

        nv &= 0x87FEu;
        if (s->oar2 & OAR2_OA2EN) {
            nv = (nv & OAR2_OA2EN) | (s->oar2 & ~OAR2_OA2EN);
        }
        s->oar2 = nv;
        break;
    }
    case R_TIMINGR:
        if (s->cr1 & CR1_PE) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: TIMINGR write while PE=1 ignored\n",
                          TYPE_LINKEDSEMI_I2C);
            break;
        }
        s->timingr = deposit32(s->timingr, 8 * byte, 8 * size, value) &
                     0xF0FFFFFFu;
        break;
    case R_TIMEOUTR:
        s->timeoutr = deposit32(s->timeoutr, 8 * byte, 8 * size, value) &
                      0x8FFF9FFFu;
        break;
    case R_SR:
        /*
         * Writing 1 to TXE flushes the transmit data register (FIFO).
         * Only bit 0 of the SR register lane may do this; bits of a
         * higher byte lane (e.g. SR+1 bit0 = BERR) must not flush.
         */
        if (ins & SR_TXE) {
            ls_i2c_fifo_reset(&s->tx_fifo);
            s->rif |= IRQ_TXE;
            ls_i2c_update_txe_rxne(s);
        }
        break;
    case R_CFR: {
        uint32_t bits = ins & 0x3F38u;

        if (bits & CFR_ADDRCF) {
            ls_i2c_clear_sr(s, SR_ADDR);
            s->cr2 &= ~CR2_START;
        }
        if (bits & CFR_NACKCF) {
            ls_i2c_clear_sr(s, SR_NACKF);
        }
        if (bits & CFR_STOPCF) {
            ls_i2c_clear_sr(s, SR_STOPF);
        }
        if (bits & CFR_BERRCF) {
            ls_i2c_clear_sr(s, SR_BERR);
        }
        if (bits & CFR_ARLOCF) {
            ls_i2c_clear_sr(s, SR_ARLO);
        }
        if (bits & CFR_OVRCF) {
            ls_i2c_clear_sr(s, SR_OVR);
        }
        if (bits & CFR_FECCF) {
            ls_i2c_clear_sr(s, SR_PECERR);
        }
        if (bits & CFR_TIMEOUTCF) {
            ls_i2c_clear_sr(s, SR_TIMEOUT);
        }
        if (bits & CFR_ALERTCF) {
            ls_i2c_clear_sr(s, SR_ALERT);
        }
        break;
    }
    case R_TXDR:
        if (!ls_i2c_fifo_push(&s->tx_fifo, value & 0xFF)) {
            qemu_log_mask(LOG_GUEST_ERROR,
                          "%s: TXDR write with full TX FIFO\n",
                          TYPE_LINKEDSEMI_I2C);
            break;
        }
        ls_i2c_update_txe_rxne(s);
        if (s->bus_owned && s->master_phase == LS_I2C_MASTER_TX) {
            s->xfer_paused = false;
            ls_i2c_master_run(s);
        }
        break;
    case R_IER:
        s->ivs |= ins & LINKEDSEMI_I2C_IRQ_MASK;
        ls_i2c_update_irq(s);
        break;
    case R_IDR:
        s->ivs &= ~(ins & LINKEDSEMI_I2C_IRQ_MASK);
        ls_i2c_update_irq(s);
        break;
    case R_ICR:
        s->rif &= ~(ins & LINKEDSEMI_I2C_IRQ_MASK);
        ls_i2c_update_irq(s);
        break;
    case R_PECR:
    case R_RXDR:
    case R_IVS:
    case R_RIF:
    case R_IFM:
    case R_STAT:
        /* Read-only, writes are ignored. */
        break;
    default:
        qemu_log_mask(LOG_UNIMP,
                      "%s: unimplemented register write at 0x%" HWADDR_PRIx
                      "\n", TYPE_LINKEDSEMI_I2C, reg + byte);
        break;
    }
}

static void linkedsemi_i2c_write(void *opaque, hwaddr addr,
                                 uint64_t value, unsigned size)
{
    LinkedSemiI2CState *s = opaque;
    hwaddr reg = addr & ~3u;
    unsigned byte = addr & 3;

    if (addr >= LINKEDSEMI_I2C_MMIO_SIZE) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write beyond register file at 0x%" HWADDR_PRIx
                      "\n", TYPE_LINKEDSEMI_I2C, addr);
        return;
    }

    if (byte + size > 4) {
        qemu_log_mask(LOG_GUEST_ERROR,
                      "%s: write crosses register boundary at 0x%" HWADDR_PRIx
                      " size %u\n", TYPE_LINKEDSEMI_I2C, addr, size);
        return;
    }

    if (reg == R_CR2) {
        ls_i2c_write_cr2(s, byte, size, value);
        return;
    }
    if (reg == R_CR1) {
        ls_i2c_write_cr1(s, byte, size, value);
        return;
    }

    ls_i2c_write_plain(s, reg, byte, size, value);
}

static const MemoryRegionOps linkedsemi_i2c_ops = {
    .read = linkedsemi_i2c_read,
    .write = linkedsemi_i2c_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 1,
        .max_access_size = 4,
    },
    .impl = {
        .min_access_size = 1,
        .max_access_size = 4,
    },
};

/* --------------------------------------------------------------------- */
/* Reset / realize                                                       */
/* --------------------------------------------------------------------- */

static void linkedsemi_i2c_reset(DeviceState *dev)
{
    LinkedSemiI2CState *s = LINKEDSEMI_I2C(dev);

    if (s->bus && (s->bus_owned || s->bus_queued)) {
        ls_i2c_release_bus(s, s->bus_owned);
    }

    s->cr1 = 0;
    s->cr2 = 0;
    s->oar1 = 0;
    s->oar2 = 0;
    s->timingr = 0;
    s->timeoutr = 0;
    s->sr = 0;
    s->ivs = 0;
    s->rif = 0;
    s->pec = 0;
    ls_i2c_fifo_reset(&s->tx_fifo);
    ls_i2c_fifo_reset(&s->rx_fifo);
    s->master_phase = LS_I2C_IDLE;
    s->slave_phase = LS_I2C_SLAVE_IDLE;
    s->xfer_addr = 0;
    s->xfer_remaining = 0;
    s->xfer_recv = false;
    s->xfer_10bit = false;
    s->xfer_quick = false;
    s->bus_owned = false;
    s->bus_queued = false;
    s->xfer_paused = false;
    s->slave_remaining = 0;
    s->slave_pec_crc = 0;
    if (s->slave) {
        LinkedSemiI2CSlave *sl = LINKEDSEMI_I2C_SLAVE(s->slave);

        sl->addr10_state = LS_I2C_ADDR10_NONE;
    }
    s->pec_crc = 0;
    s->pec_active = false;
    ls_i2c_update_irq(s);
}

static void linkedsemi_i2c_realize(DeviceState *dev, Error **errp)
{
    LinkedSemiI2CState *s = LINKEDSEMI_I2C(dev);

    if (s->i2c_bus) {
        s->bus = s->i2c_bus;
    } else {
        g_autofree char *name = g_strdup_printf("i2c.%u", s->device_id);
        s->bus = i2c_init_bus(dev, name);
    }

    memory_region_init_io(&s->iomem, OBJECT(dev), &linkedsemi_i2c_ops, s,
                          TYPE_LINKEDSEMI_I2C, LINKEDSEMI_I2C_MMIO_SIZE);
    sysbus_init_mmio(SYS_BUS_DEVICE(dev), &s->iomem);
    sysbus_init_irq(SYS_BUS_DEVICE(dev), &s->irq);

    if (s->target_mode) {
        s->slave = i2c_slave_new(TYPE_LINKEDSEMI_I2C_SLAVE, 0xFF);
        LINKEDSEMI_I2C_SLAVE(s->slave)->controller = s;
        i2c_slave_realize_and_unref(s->slave, s->bus, &error_abort);
    }

    s->master_bh = qemu_bh_new(ls_i2c_master_bh, s);

    linkedsemi_i2c_reset(dev);
}

static void linkedsemi_i2c_unrealize(DeviceState *dev)
{
    LinkedSemiI2CState *s = LINKEDSEMI_I2C(dev);

    if (s->bus && (s->bus_owned || s->bus_queued)) {
        ls_i2c_release_bus(s, s->bus_owned);
    }

    if (s->master_bh) {
        qemu_bh_delete(s->master_bh);
        s->master_bh = NULL;
    }

    if (s->slave) {
        LINKEDSEMI_I2C_SLAVE(s->slave)->controller = NULL;
        s->slave = NULL;
    }
}

static const VMStateDescription vmstate_linkedsemi_i2c = {
    .name = TYPE_LINKEDSEMI_I2C,
    .version_id = 1,
    .minimum_version_id = 1,
    .fields = (const VMStateField[]) {
        VMSTATE_UINT32(cr1, LinkedSemiI2CState),
        VMSTATE_UINT32(cr2, LinkedSemiI2CState),
        VMSTATE_UINT32(oar1, LinkedSemiI2CState),
        VMSTATE_UINT32(oar2, LinkedSemiI2CState),
        VMSTATE_UINT32(timingr, LinkedSemiI2CState),
        VMSTATE_UINT32(timeoutr, LinkedSemiI2CState),
        VMSTATE_UINT32(sr, LinkedSemiI2CState),
        VMSTATE_UINT32(ivs, LinkedSemiI2CState),
        VMSTATE_UINT32(rif, LinkedSemiI2CState),
        VMSTATE_UINT8(pec, LinkedSemiI2CState),
        VMSTATE_UINT8(pec_crc, LinkedSemiI2CState),
        VMSTATE_BOOL(pec_active, LinkedSemiI2CState),
        VMSTATE_UINT32(slave_remaining, LinkedSemiI2CState),
        VMSTATE_UINT8(slave_pec_crc, LinkedSemiI2CState),
        VMSTATE_UINT8_ARRAY(tx_fifo.buf, LinkedSemiI2CState,
                            LINKEDSEMI_I2C_FIFO_DEPTH),
        VMSTATE_UINT8(tx_fifo.head, LinkedSemiI2CState),
        VMSTATE_UINT8(tx_fifo.level, LinkedSemiI2CState),
        VMSTATE_UINT8_ARRAY(rx_fifo.buf, LinkedSemiI2CState,
                            LINKEDSEMI_I2C_FIFO_DEPTH),
        VMSTATE_UINT8(rx_fifo.head, LinkedSemiI2CState),
        VMSTATE_UINT8(rx_fifo.level, LinkedSemiI2CState),
        VMSTATE_UINT32(xfer_addr, LinkedSemiI2CState),
        VMSTATE_UINT32(xfer_remaining, LinkedSemiI2CState),
        VMSTATE_BOOL(xfer_recv, LinkedSemiI2CState),
        VMSTATE_BOOL(xfer_10bit, LinkedSemiI2CState),
        VMSTATE_BOOL(bus_owned, LinkedSemiI2CState),
        VMSTATE_BOOL(xfer_paused, LinkedSemiI2CState),
        VMSTATE_UINT32(master_phase, LinkedSemiI2CState),
        VMSTATE_UINT32(slave_phase, LinkedSemiI2CState),
        VMSTATE_END_OF_LIST()
    },
};

static Property linkedsemi_i2c_properties[] = {
    DEFINE_PROP_UINT32("clock-frequency", LinkedSemiI2CState,
                       clock_frequency, 16000000),
    DEFINE_PROP_BOOL("timing-mode", LinkedSemiI2CState, timing_mode, false),
    DEFINE_PROP_LINK("i2c-bus", LinkedSemiI2CState, i2c_bus,
                     TYPE_I2C_BUS, I2CBus *),
    DEFINE_PROP_BOOL("target-mode", LinkedSemiI2CState, target_mode, true),
    DEFINE_PROP_UINT8("device-id", LinkedSemiI2CState, device_id, 0),
    DEFINE_PROP_END_OF_LIST(),
};

static void linkedsemi_i2c_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = linkedsemi_i2c_realize;
    dc->unrealize = linkedsemi_i2c_unrealize;
    dc->reset = linkedsemi_i2c_reset;
    dc->vmsd = &vmstate_linkedsemi_i2c;
    device_class_set_props(dc, linkedsemi_i2c_properties);
    /*
     * The controller is instantiated by the machine: its MMIO window and
     * IRQ line are wired there, so it cannot usefully be created with
     * -device.
     */
    dc->user_creatable = false;
}

static const TypeInfo linkedsemi_i2c_types[] = {
    {
        .name = TYPE_LINKEDSEMI_I2C,
        .parent = TYPE_SYS_BUS_DEVICE,
        .instance_size = sizeof(LinkedSemiI2CState),
        .class_init = linkedsemi_i2c_class_init,
    },
    {
        .name = TYPE_LINKEDSEMI_I2C_SLAVE,
        .parent = TYPE_I2C_SLAVE,
        .instance_size = sizeof(LinkedSemiI2CSlave),
        .class_size = sizeof(I2CSlaveClass),
        .class_init = linkedsemi_i2c_slave_class_init,
    },
};

DEFINE_TYPES(linkedsemi_i2c_types)

/*
 * Create, realize and map a Linkedsemi I2C controller.
 *
 * @addr: MMIO base address
 * @irq:  controller interrupt line; may be NULL when the line is unused
 * @bus:  I2C bus to attach to, or NULL to let the controller create one
 *
 * Returns: pointer to the created DeviceState
 */
DeviceState *linkedsemi_i2c_create(hwaddr addr, qemu_irq irq, I2CBus *bus,
                                   uint8_t device_id)
{
    DeviceState *dev = qdev_new(TYPE_LINKEDSEMI_I2C);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);

    qdev_prop_set_uint8(dev, "device-id", device_id);
    if (bus) {
        object_property_set_link(OBJECT(dev), "i2c-bus", OBJECT(bus),
                                 &error_fatal);
    }

    sysbus_realize_and_unref(sbd, &error_fatal);
    sysbus_mmio_map(sbd, 0, addr);
    if (irq) {
        sysbus_connect_irq(sbd, 0, irq);
    }

    return dev;
}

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

#ifndef HW_I2C_LINKEDSEMI_I2C_H
#define HW_I2C_LINKEDSEMI_I2C_H

#include "hw/sysbus.h"
#include "hw/i2c/i2c.h"
#include "qemu/timer.h"

#define TYPE_LINKEDSEMI_I2C "linkedsemi-i2c"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiI2CState, LINKEDSEMI_I2C)

/* Register offsets, matching the hardware manual and reg_i2c_type.h. */
#define R_CR1       0x00
#define R_CR2       0x04
#define R_OAR1      0x08
#define R_OAR2      0x0C
#define R_TIMINGR   0x10
#define R_TIMEOUTR  0x14
#define R_SR        0x18
#define R_CFR       0x1C
#define R_PECR      0x20
#define R_RXDR      0x24
#define R_TXDR      0x28
#define R_IER       0x2C
#define R_IDR       0x30
#define R_IVS       0x34
#define R_RIF       0x38
#define R_IFM       0x3C
#define R_ICR       0x40
#define R_STAT      0x44

#define LINKEDSEMI_I2C_FIFO_DEPTH   8
#define LINKEDSEMI_I2C_MMIO_SIZE    0x1000

/* CR1 */
#define CR1_PE          (1u << 0)
#define CR1_DNF_SHIFT   8
#define CR1_DNF_MASK    (0xFu << CR1_DNF_SHIFT)
#define CR1_TXDMAEN     (1u << 14)
#define CR1_RXDMAEN     (1u << 15)
#define CR1_SBC         (1u << 16)
#define CR1_NOSTRETCH   (1u << 17)
#define CR1_GCEN        (1u << 19)
#define CR1_SMBHEN      (1u << 20)
#define CR1_SMBDEN      (1u << 21)
#define CR1_ALERTEN     (1u << 22)
#define CR1_PECEN       (1u << 23)
#define CR1_TXFTH_SHIFT 24
#define CR1_TXFTH_MASK  (0x7u << CR1_TXFTH_SHIFT)
#define CR1_RXFTH_SHIFT 28
#define CR1_RXFTH_MASK  (0x7u << CR1_RXFTH_SHIFT)

/* CR2 */
#define CR2_SADD_MASK   0x3FFu
#define CR2_RD_WRN      (1u << 10)
#define CR2_ADD10       (1u << 11)
#define CR2_HEAD10R     (1u << 12)
#define CR2_START       (1u << 13)
#define CR2_STOP        (1u << 14)
#define CR2_NACK        (1u << 15)
#define CR2_NBYTES_SHIFT 16
#define CR2_NBYTES_MASK (0xFFu << CR2_NBYTES_SHIFT)
#define CR2_RELOAD      (1u << 24)
#define CR2_AUTOEND     (1u << 25)
#define CR2_PECBYTE     (1u << 26)
#define CR2_SLV_NBYTES_UPD (1u << 27)
#define CR2_QUICK_SHIFT 28
#define CR2_QUICK_MASK  (3u << CR2_QUICK_SHIFT)
#define CR2_QUICK_RD    (3u << CR2_QUICK_SHIFT)

/* OAR1 */
#define OAR1_OA1EN      (1u << 15)
#define OAR1_OA1MODE    (1u << 10)

/* OAR2 */
#define OAR2_OA2EN      (1u << 15)
#define OAR2_OA2MSK_SHIFT 8

/* SR */
#define SR_TXE          (1u << 0)
#define SR_RXNE         (1u << 2)
#define SR_ADDR         (1u << 3)
#define SR_NACKF        (1u << 4)
#define SR_STOPF        (1u << 5)
#define SR_TC           (1u << 6)
#define SR_TCR          (1u << 7)
#define SR_BERR         (1u << 8)
#define SR_ARLO         (1u << 9)
#define SR_OVR          (1u << 10)
#define SR_PECERR       (1u << 11)
#define SR_TIMEOUT      (1u << 12)
#define SR_ALERT        (1u << 13)
#define SR_BUSY         (1u << 15)
#define SR_DIR          (1u << 16)
#define SR_ADDCODE_SHIFT 17
#define SR_ADDCODE_MASK (0x7Fu << SR_ADDCODE_SHIFT)
#define SR_TXFLV_SHIFT  24
#define SR_RXFLV_SHIFT  28

/* CFR (same bit positions as the matching SR flags) */
#define CFR_ADDRCF      (1u << 3)
#define CFR_NACKCF      (1u << 4)
#define CFR_STOPCF      (1u << 5)
#define CFR_BERRCF      (1u << 8)
#define CFR_ARLOCF      (1u << 9)
#define CFR_OVRCF       (1u << 10)
#define CFR_FECCF       (1u << 11)
#define CFR_TIMEOUTCF   (1u << 12)
#define CFR_ALERTCF     (1u << 13)

/* Interrupt bit layout shared by IER/IDR/IVS/RIF/IFM/ICR. */
#define IRQ_TXE         (1u << 0)
#define IRQ_RXNE        (1u << 2)
#define IRQ_ADDR        (1u << 3)
#define IRQ_NACK        (1u << 4)
#define IRQ_STOP        (1u << 5)
#define IRQ_TC          (1u << 6)
#define IRQ_TCR         (1u << 7)
#define IRQ_BERR        (1u << 8)
#define IRQ_ARLO        (1u << 9)
#define IRQ_OVR         (1u << 10)
#define IRQ_PECE        (1u << 11)
#define IRQ_TOUT        (1u << 12)
#define IRQ_ALERT       (1u << 13)
#define LINKEDSEMI_I2C_IRQ_MASK 0x3FFDu

/* Simple circular byte FIFO: head is the read index, level the fill. */
typedef struct LinkedSemiI2CFifo {
    uint8_t buf[LINKEDSEMI_I2C_FIFO_DEPTH];
    uint8_t head;
    uint8_t level;
} LinkedSemiI2CFifo;

/*
 * Master phase: the transfer started through CR2.START.  This is the FSM
 * reported in STAT.FSM while this controller drives the bus.
 *
 *   IDLE -- CR2.START=1, bus free ----> ADDR*
 *        `- CR2.START=1, bus busy ----> WAIT_BUS
 *                                          +- bus granted (BH) -> retry START
 *                                          `- STOP -------------> STOP* --> IDLE
 *
 *   ADDR* -- address ACK, TX ----------> MASTER_TX
 *         `- address ACK, RX ----------> MASTER_RX
 *
 *   MASTER_TX --+
 *   MASTER_RX --+
 *               |
 *               +- window done, RELOAD=1 --------------> WAIT_TCR
 *               +- window done, RELOAD=0, AUTOEND=0 ---> WAIT_TC
 *               `- window done, RELOAD=0, AUTOEND=1 ---> STOP* --> IDLE
 *
 *   WAIT_TCR -- NBYTES write ----------> MASTER_TX / MASTER_RX
 *            +- START -----------------> ADDR*
 *            `- STOP ------------------> STOP* --> IDLE
 *
 *   WAIT_TC  -- write RELOAD=1, then NBYTES --> MASTER_TX / MASTER_RX
 *            +- START -----------------------> ADDR*
 *            `- STOP ------------------------> STOP* --> IDLE
 *               (entered with RELOAD=0; NBYTES without setting RELOAD
 *                first only updates the shadow and waits for START)
 *
 *   NACK:  ADDR* / MASTER_TX ----------> STOP* --> IDLE
 *   FIFO:  MASTER_TX, TX FIFO empty ---> pause (resume on TXDR write)
 *          MASTER_RX, RX FIFO full ----> pause (resume on RXDR read)
 *   Quick: IDLE -- START+STOP ---------> STOP* --> IDLE
 *   Reset: any ------------------------> IDLE
 *
 * "*" marks a transient phase left within the same MMIO access; the
 * corresponding STAT.FSM code is never observed by software.
 */
typedef enum LinkedSemiI2CPhase {
    LS_I2C_IDLE = 0,     /* PE=0 or no transfer in progress */
    LS_I2C_WAIT_BUS,     /* START pending while another master owns the bus */
    LS_I2C_ADDR,         /* master address phase in progress */
    LS_I2C_MASTER_TX,    /* master transmit: bytes moving to the bus */
    LS_I2C_MASTER_RX,    /* master receive: bytes moving from the bus */
    LS_I2C_WAIT_TC,      /* window done (RELOAD=0); wait START/STOP/NBYTES */
    LS_I2C_WAIT_TCR,     /* RELOAD window done; waiting for a new NBYTES */
    LS_I2C_STOP,         /* STOP being generated, bus to be released */
} LinkedSemiI2CPhase;

/*
 * Target phase: traffic addressed to this controller by another master.
 * It is independent of the master phase, but a controller that is itself
 * issuing the START never matches its own address: the hardware has one
 * state machine, and its address comparator is inactive while it is the
 * master.  "write"/"read" are the external master's direction; a repeated
 * START from that master re-runs the address phase.
 *
 *   any -- address match, R/W=0 (master writes) ----> SLAVE_RX
 *       `- address match, R/W=1 (master reads) -----> SLAVE_TX
 *          (SR.ADDR/ADDCODE raised, PECBYTE/NACK cleared, SBC window armed)
 *
 *   SLAVE_RX -- byte received ---------> SLAVE_RX  (RX FIFO; PEC checked)
 *            +- CR2.NACK --------------> SLAVE_RX  (byte NACKed, NACKF)
 *            +- repeated START, R/W=1 -> SLAVE_TX
 *            `- SBC window done -------> SLAVE_RX  (TCR if RELOAD, else TC)
 *
 *   SLAVE_TX -- byte requested --------> SLAVE_TX  (TX FIFO; 0xFF if empty)
 *            +- master NACK -----------> SLAVE_TX  (normal end of read)
 *            +- repeated START, R/W=0 -> SLAVE_RX
 *            `- SBC window done -------> SLAVE_TX  (TCR if RELOAD, else TC)
 *
 *   Same-direction repeated START stays in the same state (self-loop not
 *   drawn).
 *
 *   SLAVE_RX / SLAVE_TX -- STOP (I2C_FINISH) --> SLAVE_IDLE + STOPF
 *   any -- PE=0 / reset ------------------------> SLAVE_IDLE
 *
 *   10-bit: the 11110 A9 A8 header enters SLAVE_RX/SLAVE_TX without ADDR;
 *   matching the low address byte raises ADDR.  Address progress is kept
 *   in LinkedSemiI2CAddr10State, not in this phase.
 *
 * The address phase is transient: the address is compared and the direction
 * decided within one event, so there is no state for it and STAT.FSM code 10
 * is never visible to software.
 */
typedef enum LinkedSemiI2CSlavePhase {
    LS_I2C_SLAVE_IDLE = 0,  /* not addressed by another master */
    LS_I2C_SLAVE_RX,        /* target receive, external master writes */
    LS_I2C_SLAVE_TX,        /* target transmit, external master reads */
} LinkedSemiI2CSlavePhase;

/*
 * One controller instance.  The master and target contexts are independent
 * and may be active at the same time.
 */
struct LinkedSemiI2CState {
    /*< private >*/
    SysBusDevice parent_obj;

    /*< public >*/
    MemoryRegion iomem;
    qemu_irq irq;
    Clock *i2c_clk;

    I2CBus *i2c_bus;         /* externally supplied bus, NULL to create one */
    I2CBus *bus;             /* bus actually used */
    I2CSlave *slave;         /* target endpoint when target-mode is on */
    QEMUBH *master_bh;       /* starts a queued transfer once bus is free */

    /* Registers; bit definitions are above. */
    uint32_t cr1;
    uint32_t cr2;
    uint32_t oar1;
    uint32_t oar2;
    uint32_t timingr;
    uint32_t timeoutr;
    uint32_t sr;             /* non-dynamic bits; TXE/RXNE are computed */
    uint32_t ivs;            /* interrupt enable mask (IER/IDR) */
    uint32_t rif;            /* raw interrupt flags (ICR clears) */
    uint8_t pec;             /* PECR: last computed PEC */
    uint8_t pec_crc;         /* running CRC-8 over address + data */
    bool pec_active;         /* PEC requested for the current window */

    LinkedSemiI2CFifo tx_fifo;   /* TXDR pushes, hardware pops */
    LinkedSemiI2CFifo rx_fifo;   /* hardware pushes, RXDR pops */

    /*
     * Master context: one transfer, snapshotted when CR2.START is written.
     * "xfer" is the address phase plus a single NBYTES window.
     */
    LinkedSemiI2CPhase master_phase;
    uint32_t xfer_addr;      /* CR2.SADD */
    uint32_t xfer_remaining; /* FIFO bytes left in the window, PEC excluded */
    bool xfer_recv;
    bool xfer_10bit;
    bool xfer_quick;
    bool bus_owned;          /* this controller drives the bus */
    bool bus_queued;         /* i2c_bus_release() still owed */
    bool xfer_paused;        /* waiting for FIFO room/data */

    /* Target context: traffic addressed to this controller. */
    LinkedSemiI2CSlavePhase slave_phase;  /* IDLE when not addressed */

    /* Byte-control window (CR1.SBC); includes the PEC byte. */
    uint32_t slave_remaining;
    uint8_t slave_pec_crc;

    /* Properties; clock_frequency and timing_mode are unused. */
    uint32_t clock_frequency;
    bool timing_mode;
    bool target_mode;
    uint8_t device_id;
};

/*
 * Create and map a Linkedsemi I2C controller.
 *
 * @addr: MMIO base address
 * @irq:  controller interrupt line; may be NULL when the line is unused
 * @bus:  I2C bus to attach to, or NULL to let the controller create one
 * @device_id: instance id used to name the bus when @bus is NULL
 *
 * Returns: pointer to the created DeviceState
 */
DeviceState *linkedsemi_i2c_create(hwaddr addr, qemu_irq irq, I2CBus *bus,
                                   uint8_t device_id);

#endif /* HW_I2C_LINKEDSEMI_I2C_H */

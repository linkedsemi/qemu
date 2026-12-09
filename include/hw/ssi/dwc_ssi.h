/*
 * Synopsys DesignWare SSI
 *
 * Copyright (c) 2026 Kangjie Huang <flamboyant.h.01@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Emulates the DesignWare SSI controller in Standard SPI mode,
 * covering the PIO/FIFO data path, interrupt outputs and cs.
 */

#ifndef HW_SSI_DWC_SSI_H
#define HW_SSI_DWC_SSI_H

#include "hw/sysbus.h"
#include "hw/ssi/ssi.h"
#include "qemu/fifo32.h"
#include "qom/object.h"

#define TYPE_DWC_SSI "dwc-ssi"
OBJECT_DECLARE_SIMPLE_TYPE(DwcSsiState, DWC_SSI)

#define DWC_SSI_MMIO_SIZE 0x1000
#define DWC_SSI_REGS_SIZE 0x14c
#define DWC_SSI_NUM_REGS \
    (DWC_SSI_REGS_SIZE / sizeof(uint32_t))

/* SSI GPIO output ordering differs from RISR/ISR bit ordering */
typedef enum DwcSsiIrq {
    DWC_SSI_IRQ_TXE,
    DWC_SSI_IRQ_TXO,
    DWC_SSI_IRQ_RXF,
    DWC_SSI_IRQ_RXO,
    DWC_SSI_IRQ_TXU,
    DWC_SSI_IRQ_RXU,
    DWC_SSI_IRQ_MST,
    DWC_SSI_IRQ_DONE,
    DWC_SSI_IRQ_AXIE,
    DWC_SSI_IRQ_COUNT,
} DwcSsiIrq;

typedef enum DwcSsiPhase {
    DWC_SSI_PHASE_IDLE,
    DWC_SSI_PHASE_STANDARD_TX_ONLY,
    DWC_SSI_PHASE_RX_ONLY,
    DWC_SSI_PHASE_EEPROM_COMMAND,
    DWC_SSI_PHASE_EEPROM_DATA,
    DWC_SSI_PHASE_STANDARD_TR,
    DWC_SSI_PHASE_COUNT,
} DwcSsiPhase;

typedef struct DwcSsiConfig {
    uint32_t num_cs;
    uint32_t fifo_depth;
    bool master_mode;
} DwcSsiConfig;

struct DwcSsiState {
    SysBusDevice parent_obj;

    MemoryRegion mmio;
    SSIBus *spi;             /* bus actually used */
    SSIBus *spi_bus;         /* externally supplied bus, NULL to create one */

    qemu_irq *cs_lines;
    qemu_irq irqs[DWC_SSI_IRQ_COUNT];

    /* External DMA handshake interface lines (SSIC_HAS_DMA == 1) */
    qemu_irq dma_tx_req, dma_tx_single;
    qemu_irq dma_rx_req, dma_rx_single;

    Fifo32 tx_fifo;
    Fifo32 rx_fifo;
    uint32_t regs[DWC_SSI_NUM_REGS];

    DwcSsiConfig cfg;

    /* Instance id used to name the SSI bus ("spi.<id>") */
    uint8_t device_id;

    uint32_t irq_latched;
    uint32_t phase;
    uint32_t remaining_frames;
    uint32_t dummy_frame;

    int active_cs;
};

/**
 * linkedsemi_dwc_ssi_create:
 * @addr: MMIO base address
 * @irq: combined interrupt line; may be NULL when the line is unused
 * @bus: SSI bus to attach to, or NULL to let the controller create one
 * @num_cs: number of chip selects
 * @device_id: instance id used to name the bus when @bus is NULL
 *
 * Create, realize and map a DWC SSI controller.  The SoC wires the nine
 * separate SSI interrupt outputs through an OR gate onto one PLIC input;
 * that is done here so every machine instance shares the same wiring.
 * When @bus is NULL the controller owns a bus named "spi.<id>", available
 * through qdev_get_child_bus(dev, "spi.<id>").
 *
 * Returns: pointer to the created DeviceState
 */
DeviceState *linkedsemi_dwc_ssi_create(hwaddr addr, qemu_irq irq,
                                       SSIBus *bus, uint32_t num_cs,
                                       uint8_t device_id);

#endif /* HW_SSI_DWC_SSI_H */

/*
 * Generic DMA hardware-handshake line conventions.
 *
 * A DMA controller with hardware handshaking exposes, per handshake
 * interface i, the named GPIO lines below. Inputs are driven by the
 * peripheral, outputs are driven by the DMA controller:
 *
 *   "dma-hs-req[i]"     in   burst transaction request (level-sensitive,
 *                            held until the DMA asserts the acknowledge)
 *   "dma-hs-single[i]"  in   single transaction status (peripheral FIFO
 *                            can accept/transmit only one data item)
 *   "dma-hs-last[i]"    in   last transaction in block (peripheral flow
 *                            controller only)
 *   "dma-hs-ack[i]"     out  transaction complete acknowledge
 *   "dma-hs-finish[i]"  out  block transfer complete
 *
 * A peripheral exposes its side of the interface with its own named GPIO
 * lines, conventionally the same base names prefixed with a direction
 * qualifier when the peripheral has several interfaces, e.g. for a
 * full-duplex SPI controller:
 *
 *   "dma-tx-req", "dma-tx-single" (outputs) and "dma-tx-ack" (input);
 *   "dma-rx-req", "dma-rx-single" (outputs) and "dma-rx-ack" (input).
 *
 * Board code connects both sides with dma_handshake_connect(). At
 * runtime the guest binds a channel to a handshake interface by
 * programming the DMA channel's SRC_PER/DEST_PER fields; the wiring
 * itself is topology, exactly as on silicon.
 */

#ifndef HW_DMA_DMA_HS_H
#define HW_DMA_DMA_HS_H

#include "hw/qdev-core.h"
#include "hw/irq.h"

#define DMA_HS_REQ_NAME    "dma-hs-req"
#define DMA_HS_SINGLE_NAME "dma-hs-single"
#define DMA_HS_LAST_NAME   "dma-hs-last"
#define DMA_HS_ACK_NAME    "dma-hs-ack"
#define DMA_HS_FINISH_NAME "dma-hs-finish"

/**
 * dma_handshake_connect:
 * @dma_dev: DMA controller device exposing the DMA_HS_*_NAME lines
 * @hs_if: handshake interface index on the DMA controller
 * @periph_dev: peripheral device
 * @req_out: name of the peripheral's request output line (may be NULL)
 * @single_out: name of the peripheral's single output line (may be NULL)
 * @last_out: name of the peripheral's last output line (may be NULL)
 * @ack_in: name of the peripheral's acknowledge input line (may be NULL)
 * @finish_in: name of the peripheral's finish input line (may be NULL)
 *
 * Connect one DMA handshake interface to one peripheral handshake
 * interface. NULL names skip the corresponding line (allowed for
 * peripherals without single/last/finish support).
 */
static inline void dma_handshake_connect(DeviceState *dma_dev, int hs_if,
                                         DeviceState *periph_dev,
                                         const char *req_out,
                                         const char *single_out,
                                         const char *last_out,
                                         const char *ack_in,
                                         const char *finish_in)
{
    if (req_out) {
        qdev_connect_gpio_out_named(periph_dev, req_out, 0,
                    qdev_get_gpio_in_named(dma_dev, DMA_HS_REQ_NAME, hs_if));
    }
    if (single_out) {
        qdev_connect_gpio_out_named(periph_dev, single_out, 0,
                    qdev_get_gpio_in_named(dma_dev, DMA_HS_SINGLE_NAME, hs_if));
    }
    if (last_out) {
        qdev_connect_gpio_out_named(periph_dev, last_out, 0,
                    qdev_get_gpio_in_named(dma_dev, DMA_HS_LAST_NAME, hs_if));
    }
    if (ack_in) {
        qdev_connect_gpio_out_named(dma_dev, DMA_HS_ACK_NAME, hs_if,
                    qdev_get_gpio_in_named(periph_dev, ack_in, 0));
    }
    if (finish_in) {
        qdev_connect_gpio_out_named(dma_dev, DMA_HS_FINISH_NAME, hs_if,
                    qdev_get_gpio_in_named(periph_dev, finish_in, 0));
    }
}

#endif /* HW_DMA_DMA_HS_H */

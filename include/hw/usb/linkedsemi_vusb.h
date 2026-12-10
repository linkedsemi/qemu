/*
 * Linkedsemi CMU910PIX Virtual_USB controller emulation.
 * moonfish <shenlifeng@linkedsemi.com>
 *
 * Copyright (c) 2026 Linkedsemi. All rights reserved.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef HW_USB_LINKEDSEMI_VUSB_H
#define HW_USB_LINKEDSEMI_VUSB_H

#include "qom/object.h"
#include "hw/sysbus.h"
#include "hw/registerfields.h"

#define TYPE_LINKEDSEMI_VUSB "linkedsemi-vusb"
OBJECT_DECLARE_SIMPLE_TYPE(LinkedSemiVusbState, LINKEDSEMI_VUSB)

/*
 * The block is a 4 KiB register mailbox shared between
 * the xHCI host on the other side of PCIe and the local CPU:
 *
 *   0x000-0x1ff   host access window: the only range a host write can reach.
 *                 A host write is recorded into the FIFO (its offset fits in
 *                 paddr[8:0]); a host read returns what the CPU published at
 *                 0x800 + N.
 *   0x200-0x20c   vendor private registers (fifo_ctrl, clkdiv,
 *                 recode_rdata0/1).  CPU side only: the host cannot reach
 *                 them and the manual gives them no mirror.
 *   0x480-0x490   vHub port block.  Written through the 0x800 + N publish
 *                 window only (0xc80-0xc90); the host reads it at 0x480 + N
 *                 but has no write path, because 0x480 does not fit in the
 *                 9 bit record address paddr[8:0].
 *   0x800-0xfff   CPU write/read port: writing 0x800 + N makes the value
 *                 visible at N
 */
#define LINKEDSEMI_VUSB_MMIO_SIZE       0x1000
#define LINKEDSEMI_VUSB_MIRROR_BASE     0x800
#define LINKEDSEMI_VUSB_MIRROR_WORDS    (LINKEDSEMI_VUSB_MIRROR_BASE / 4)
/* Highest offset the host side can touch (UM V0.6 §3.36) */
#define LINKEDSEMI_VUSB_HOST_WINDOW_END 0x200
/*
 * 32 records of {byte offset, pwrite, data}, see recode_rdata0/1.  The offset
 * always fits in the 9-bit paddr field because the host side stops at 0x1ff.
 * Depth 32 confirmed by chip designer.
 */
#define LINKEDSEMI_VUSB_FIFO_DEPTH          32
/* FRINDEX / MFINDEX advance once per USB 2.0 microframe */
#define LINKEDSEMI_VUSB_MICROFRAME_NS       125000


/* Capability registers */
#define LINKEDSEMI_R_VUSB_CAPLENGTH     0x000
#define LINKEDSEMI_R_VUSB_HCSPARAMS     0x004
#define LINKEDSEMI_R_VUSB_HCCPARAMS     0x008
#define LINKEDSEMI_R_VUSB_HCSP_PORTROUTE0 0x00c
#define LINKEDSEMI_R_VUSB_HCSP_PORTROUTE1 0x010
#define LINKEDSEMI_R_VUSB_DBOFF         0x014
#define LINKEDSEMI_R_VUSB_RTSOFF        0x018
#define LINKEDSEMI_R_VUSB_HCCPARAMS2    0x01c

/* Operational registers */
#define LINKEDSEMI_R_VUSB_USBCMD        0x080
#define LINKEDSEMI_R_VUSB_USBSTS        0x084
#define LINKEDSEMI_R_VUSB_USBINTR       0x088
#define LINKEDSEMI_R_VUSB_FRINDEX       0x08c
#define LINKEDSEMI_R_VUSB_CTRLDSSEGMENT 0x090
#define LINKEDSEMI_R_VUSB_PERIODICLISTBASE 0x094
#define LINKEDSEMI_R_VUSB_ASYNCLISTADDR 0x098
#define LINKEDSEMI_R_VUSB_CRCR_HI       0x09c
#define LINKEDSEMI_R_VUSB_DCBAAP_LO     0x0b0
#define LINKEDSEMI_R_VUSB_DCBAAP_HI     0x0b4
#define LINKEDSEMI_R_VUSB_CONFIG        0x0b8
#define LINKEDSEMI_R_VUSB_CONFIGFLAG    0x0c0
#define LINKEDSEMI_R_VUSB_PORTSC1       0x0c4

/* Extended capability registers */
#define LINKEDSEMI_R_VUSB_LEGSUP        0x100
#define LINKEDSEMI_R_VUSB_LEGCTLSTS     0x104
#define LINKEDSEMI_R_VUSB_SUP_PROTOCOL_0 0x110
#define LINKEDSEMI_R_VUSB_SUP_PROTOCOL_1 0x114
#define LINKEDSEMI_R_VUSB_SUP_PROTOCOL_2 0x118
#define LINKEDSEMI_R_VUSB_SUP_PROTOCOL_3 0x11c

/* Doorbells, write only */
#define LINKEDSEMI_VUSB_NR_DOORBELLS    8
#define LINKEDSEMI_R_VUSB_DOORBELL(n)   (0x130 + 4 * (n))

/* Runtime registers */
#define LINKEDSEMI_R_VUSB_MFINDEX       0x1a0
#define LINKEDSEMI_R_VUSB_IMAN          0x1c0
#define LINKEDSEMI_R_VUSB_IMOD          0x1c4
#define LINKEDSEMI_R_VUSB_ERSTSZ        0x1c8
#define LINKEDSEMI_R_VUSB_ERSTBA_LO     0x1d0
#define LINKEDSEMI_R_VUSB_ERSTBA_HI     0x1d4
#define LINKEDSEMI_R_VUSB_ERDP_LO       0x1d8
#define LINKEDSEMI_R_VUSB_ERDP_HI       0x1dc

/* Vendor-Specific Private Registers (FIFO & Control) */
#define LINKEDSEMI_R_VUSB_FIFO_CTRL     0x200
#define LINKEDSEMI_R_VUSB_CLKDIV        0x204
#define LINKEDSEMI_R_VUSB_RECORD_RDATA1 0x208
#define LINKEDSEMI_R_VUSB_RECORD_RDATA0 0x20c

/* Mapped vHub Port & Doorbell Registers (xHCI-compatible) */
#define LINKEDSEMI_R_VUSB_PORTSC        0x480
#define LINKEDSEMI_R_VUSB_PORTPMSC      0x484
#define LINKEDSEMI_R_VUSB_PORTLI        0x488
#define LINKEDSEMI_R_VUSB_PORTLPMC      0x48c
#define LINKEDSEMI_R_VUSB_PORT_DOORBELL 0x490


/* 0x200: fifo_ctrl */
REG32(LINKEDSEMI_VUSB_FIFO_CTRL, LINKEDSEMI_R_VUSB_FIFO_CTRL)
    /* 0x200[0]: rw, but not modelled */
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, READ_DATA_IN_SEL,         0,  1)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, DATAIN_INTR_EN,           1,  1)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, DATAIN_INTR_CLR,          2,  1)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, DATAIN_INTR_RAW,          3,  1)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, OVERRUN_ERR_INTR_EN,      4,  1)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, OVERRUN_ERR_INTR_CLR,     5,  1)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, OVERRUN_ERR_INTR_RAW,     6,  1)
    /* 0x200[7]: s_time_count_en, gates the FRINDEX / MFINDEX counter */
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, TIME_COUNT_EN,            7,  1)
    /* 0x200[8]: clears the micro-frame counter behind FRINDEX / MFINDEX */
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, COUNT_NUM_CLR,            8,  1)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, RAM_DATA_INDEX,           9,  6)
    FIELD(LINKEDSEMI_VUSB_FIFO_CTRL, RAM_INTR_THRES,          15,  6)

/* 0x208: record_rdata1 */
REG32(LINKEDSEMI_VUSB_RECORD_RDATA1, LINKEDSEMI_R_VUSB_RECORD_RDATA1)
    FIELD(LINKEDSEMI_VUSB_RECORD_RDATA1, PWRITE, 0, 1)
    FIELD(LINKEDSEMI_VUSB_RECORD_RDATA1, PADDR,  1, 9)


typedef struct LinkedSemiVusbRecord {
    uint32_t addr;          /* recode_rdata1 paddr[9:1], byte offset < 0x200 */
    uint32_t data;          /* recode_rdata0 pwdata */
    bool     is_write;      /* recode_rdata1 pwrite */
} LinkedSemiVusbRecord;

struct LinkedSemiVusbState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    qemu_irq     irq;

    uint32_t     regs[LINKEDSEMI_VUSB_MIRROR_WORDS];

    uint32_t     fifo_ctrl;     /* rw bits of fifo_ctrl only */
    bool         datain_raw;
    bool         overrun_raw;
    uint32_t     clkdiv;

    LinkedSemiVusbRecord rec[LINKEDSEMI_VUSB_FIFO_DEPTH];
    uint32_t     rec_head;
    uint32_t     rec_tail;
    uint32_t     rec_count;

    /*
     * Micro-frame counter behind FRINDEX / MFINDEX (UM V0.6 §3.36.2.12 and
     * §3.36.2.36, p.4261/p.4264).  frame_ns accumulates the time counted while
     * fifo_ctrl.s_time_count_en is set, i.e. clearing that bit freezes the
     * counter; frame_last_ns is the absolute QEMU_CLOCK_VIRTUAL timestamp that
     * has already been folded into frame_ns.
     */
    int64_t      frame_ns;
    int64_t      frame_last_ns;
};

DeviceState *linkedsemi_vusb_create(hwaddr addr, qemu_irq irq);

#endif /* HW_USB_LINKEDSEMI_VUSB_H */

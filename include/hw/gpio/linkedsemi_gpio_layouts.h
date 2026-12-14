/*
 * Linkedsemi GPIO private tables.
 *
 * This header is private to linkedsemi_gpio.c: it defines the per-pin
 * layout table and the register descriptor table.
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

#ifndef HW_GPIO_LINKEDSEMI_GPIO_LAYOUTS_H
#define HW_GPIO_LINKEDSEMI_GPIO_LAYOUTS_H

#include <stdint.h>

#include "qemu/compiler.h"

/*
 * Register definitions from CMU910_gpio.xlsx.
 *
 * Address ranges:
 *   0x020-0x0c4  function1..function5 enables
 *   0x0c8-0x0e8  output data
 *   0x0ec-0x10c  output enable
 *   0x110-0x130  input data (read-only, computed)
 *   0x134-0x154  input enable
 *   0x158-0x178  reserved (ren)
 *   0x17c-0x19c  open-drain enable (J/K only)
 *   0x1a0-0x1c8  pull-up
 *   0x1cc-0x1ec  pull-down
 *   0x1f0-0x27c  drive strength ds0..ds3
 *   0x280-0x2a0  Schmitt trigger
 *   0x2a4-0x2c4  slew rate
 *   0x2c8-0x2cc  crossbar and debug select
 *   0x2d0        interrupt output select
 *   0x2d4-0x510  interrupt mask/clear/raw/status
 *   0x514-0x54c  analog enable, APB EXTI, IO voltage, UART crossbar
 */

#define NO_REG 0xffff

#define MASK32    0xffffffffU
#define MASK16    0x0000ffffU
#define MASK_HI16 0xffff0000U
#define MASK_LO8  0x000000ffU
#define MASK_HI8  0xff000000U

/* Register offsets, named after the Excel register names. */

/* Function enables */
#define R_FUNC1_ABCD_EN 0x020
#define R_FUNC1_EFGH_EN 0x024
#define R_FUNC1_IJKL_EN 0x028
#define R_FUNC1_MNOP_EN 0x02c
#define R_FUNC1_QRST_EN 0x030
#define R_FUNC1_UVWX_EN 0x034
#define R_FUNC1_YZEEFF_EN 0x038
#define R_FUNC1_AABBCCDD_EN 0x03c
#define R_FUNC1_JTAGMS_EN 0x040
#define R_FUNC2_ABCD_EN 0x044
#define R_FUNC2_EFGH_EN 0x048
#define R_FUNC2_IJKL_EN 0x04c
#define R_FUNC2_MNOP_EN 0x050
#define R_FUNC2_QRST_EN 0x054
#define R_FUNC2_UVWX_EN 0x058
#define R_FUNC2_YZEEFF_EN 0x05c
#define R_FUNC2_AABBCCDD_EN 0x060
#define R_FUNC2_JTAGMS_EN 0x064
#define R_FUNC3_ABCD_EN 0x068
#define R_FUNC3_EFGH_EN 0x06c
#define R_FUNC3_IJKL_EN 0x070
#define R_FUNC3_MNOP_EN 0x074
#define R_FUNC3_QRST_EN 0x078
#define R_FUNC3_UVWX_EN 0x07c
#define R_FUNC3_YZEEFF_EN 0x080
#define R_FUNC3_AABBCCDD_EN 0x084
#define R_FUNC4_ABCD_EN 0x088
#define R_FUNC4_EFGH_EN 0x08c
#define R_FUNC4_IJKL_EN 0x090
#define R_FUNC4_MNOP_EN 0x094
#define R_FUNC4_QRST_EN 0x098
#define R_FUNC4_UVWX_EN 0x09c
#define R_FUNC4_YZEEFF_EN 0x0a0
#define R_FUNC4_AABBCCDD_EN 0x0a4
#define R_FUNC5_ABCD_EN 0x0a8
#define R_FUNC5_EFGH_EN 0x0ac
#define R_FUNC5_IJKL_EN 0x0b0
#define R_FUNC5_MNOP_EN 0x0b4
#define R_FUNC5_QRST_EN 0x0b8
#define R_FUNC5_UVWX_EN 0x0bc
#define R_FUNC5_YZEEFF_EN 0x0c0
#define R_FUNC5_AABBCCDD_EN 0x0c4

/* Output data */
#define R_GPABCD_O 0x0c8
#define R_GPEFGH_O 0x0cc
#define R_GPIJKL_O 0x0d0
#define R_GPMNOP_O 0x0d4
#define R_GPQRST_O 0x0d8
#define R_GPUVWX_O 0x0dc
#define R_GPYZEEFF_O 0x0e0
#define R_GPAABBCCDD_O 0x0e4
#define R_GPJTAGMS_O 0x0e8

/* Output enable */
#define R_GPABCD_OE 0x0ec
#define R_GPEFGH_OE 0x0f0
#define R_GPIJKL_OE 0x0f4
#define R_GPMNOP_OE 0x0f8
#define R_GPQRST_OE 0x0fc
#define R_GPUVWX_OE 0x100
#define R_GPYZEEFF_OE 0x104
#define R_GPAABBCCDD_OE 0x108
#define R_GPJTAGMS_OE 0x10c

/* Input data (read-only) */
#define R_GPABCD_I 0x110
#define R_GPEFGH_I 0x114
#define R_GPIJKL_I 0x118
#define R_GPMNOP_I 0x11c
#define R_GPQRST_I 0x120
#define R_GPUVWX_I 0x124
#define R_GPYZEEFF_I 0x128
#define R_GPAABBCCDD_I 0x12c
#define R_GPJTAGMS_I 0x130

/* Input enable */
#define R_GPABCD_IE 0x134
#define R_GPEFGH_IE 0x138
#define R_GPIJKL_IE 0x13c
#define R_GPMNOP_IE 0x140
#define R_GPQRST_IE 0x144
#define R_GPUVWX_IE 0x148
#define R_GPYZEEFF_IE 0x14c
#define R_GPAABBCCDD_IE 0x150
#define R_GPJTAGMS_IE 0x154

/* Reserved ren */
#define R_GPABCD_REN 0x158
#define R_GPEFGH_REN 0x15c
#define R_GPIJKL_REN 0x160
#define R_GPMNOP_REN 0x164
#define R_GPQRST_REN 0x168
#define R_GPUVWX_REN 0x16c
#define R_GPYZEEFF_REN 0x170
#define R_GPAABBCCDD_REN 0x174
#define R_GPJTAGMS_REN 0x178

/* Open-drain enable */
#define R_GPABCD_ODE 0x17c
#define R_GPEFGH_ODE 0x180
#define R_GPIJKL_ODE 0x184
#define R_GPMNOP_ODE 0x188
#define R_GPQRST_ODE 0x18c
#define R_GPUVWX_ODE 0x190
#define R_GPYZEEFF_ODE 0x194
#define R_GPAABBCCDD_ODE 0x198
#define R_GPJTAGMS_ODE 0x19c

/* Pull-up */
#define R_GPABCD_PU 0x1a0
#define R_GPEFGH_PU 0x1a4
#define R_GPIL_PU 0x1a8
#define R_GPJ_PU 0x1ac
#define R_GPK_PU 0x1b0
#define R_GPMNOP_PU 0x1b4
#define R_GPQRST_PU 0x1b8
#define R_GPUVWX_PU 0x1bc
#define R_GPYZEEFF_PU 0x1c0
#define R_GPAABBCCDD_PU 0x1c4
#define R_GPJTAGMS_PU 0x1c8

/* Pull-down */
#define R_GPABCD_PD 0x1cc
#define R_GPEFGH_PD 0x1d0
#define R_GPIJKL_PD 0x1d4
#define R_GPMNOP_PD 0x1d8
#define R_GPQRST_PD 0x1dc
#define R_GPUVWX_PD 0x1e0
#define R_GPYZEEFF_PD 0x1e4
#define R_GPAABBCCDD_PD 0x1e8
#define R_GPJTAGMS_PD 0x1ec

/* Drive strength ds0 */
#define R_GPABCD_DS0 0x1f0
#define R_GPEFGH_DS0 0x1f4
#define R_GPIJKL_DS0 0x1f8
#define R_GPMNOP_DS0 0x1fc
#define R_GPQRST_DS0 0x200
#define R_GPUVWX_DS0 0x204
#define R_GPYZEEFF_DS0 0x208
#define R_GPAABBCCDD_DS0 0x20c
#define R_GPJTAGMS_DS0 0x210

/* Drive strength ds1 */
#define R_GPABCD_DS1 0x214
#define R_GPEFGH_DS1 0x218
#define R_GPIJKL_DS1 0x21c
#define R_GPMNOP_DS1 0x220
#define R_GPQRST_DS1 0x224
#define R_GPUVWX_DS1 0x228
#define R_GPYZEEFF_DS1 0x22c
#define R_GPAABBCCDD_DS1 0x230
#define R_GPJTAGMS_DS1 0x234

/* Drive strength ds2 */
#define R_GPABCD_DS2 0x238
#define R_GPEFGH_DS2 0x23c
#define R_GPIJKL_DS2 0x240
#define R_GPMNOP_DS2 0x244
#define R_GPQRST_DS2 0x248
#define R_GPUVWX_DS2 0x24c
#define R_GPYZEEFF_DS2 0x250
#define R_GPAABBCCDD_DS2 0x254
#define R_GPJTAGMS_DS2 0x258

/* Drive strength ds3 */
#define R_GPABCD_DS3 0x25c
#define R_GPEFGH_DS3 0x260
#define R_GPIJKL_DS3 0x264
#define R_GPMNOP_DS3 0x268
#define R_GPQRST_DS3 0x26c
#define R_GPUVWX_DS3 0x270
#define R_GPYZEEFF_DS3 0x274
#define R_GPAABBCCDD_DS3 0x278
#define R_GPJTAGMS_DS3 0x27c

/* Schmitt trigger */
#define R_GPABCD_ST 0x280
#define R_GPEFGH_ST 0x284
#define R_GPIJKL_ST 0x288
#define R_GPMNOP_ST 0x28c
#define R_GPQRST_ST 0x290
#define R_GPUVWX_ST 0x294
#define R_GPYZEEFF_ST 0x298
#define R_GPAABBCCDD_ST 0x29c
#define R_GPJTAGMS_ST 0x2a0

/* Slew rate */
#define R_GPABCD_SL 0x2a4
#define R_GPEFGH_SL 0x2a8
#define R_GPIJKL_SL 0x2ac
#define R_GPMNOP_SL 0x2b0
#define R_GPQRST_SL 0x2b4
#define R_GPUVWX_SL 0x2b8
#define R_GPYZEEFF_SL 0x2bc
#define R_GPAABBCCDD_SL 0x2c0
#define R_GPJTAGMS_SL 0x2c4

/* Crossbar and debug */
#define R_MULTIPLEX_SEL 0x2c8
#define R_SIG_SEL 0x2cc

/* Interrupt output select */
#define R_GPIO_INTR_SEL 0x2d0

/* Interrupt registers */
#define R_GPAB_INTR0_MSK 0x2d4
#define R_GPCD_INTR0_MSK 0x2d8
#define R_GPEF_INTR0_MSK 0x2dc
#define R_GPGH_INTR0_MSK 0x2e0
#define R_GPIJ_INTR0_MSK 0x2e4
#define R_GPKL_INTR0_MSK 0x2e8
#define R_GPMN_INTR0_MSK 0x2ec
#define R_GPOP_INTR0_MSK 0x2f0
#define R_GPQR_INTR0_MSK 0x2f4
#define R_GPST_INTR0_MSK 0x2f8
#define R_GPUV_INTR0_MSK 0x2fc
#define R_GPWX_INTR0_MSK 0x300
#define R_GPYZ_INTR0_MSK 0x304
#define R_GPEEFF_INTR0_MSK 0x308
#define R_GPAABB_INTR0_MSK 0x30c
#define R_GPCCDD_INTR0_MSK 0x310
#define R_GPJTAGMS_INTR0_MSK 0x314
#define R_GPAIO_INTR0_MSK 0x318
#define R_GPAB_INTR0_CLR 0x31c
#define R_GPCD_INTR0_CLR 0x320
#define R_GPEF_INTR0_CLR 0x324
#define R_GPGH_INTR0_CLR 0x328
#define R_GPIJ_INTR0_CLR 0x32c
#define R_GPKL_INTR0_CLR 0x330
#define R_GPMN_INTR0_CLR 0x334
#define R_GPOP_INTR0_CLR 0x338
#define R_GPQR_INTR0_CLR 0x33c
#define R_GPST_INTR0_CLR 0x340
#define R_GPUV_INTR0_CLR 0x344
#define R_GPWX_INTR0_CLR 0x348
#define R_GPYZ_INTR0_CLR 0x34c
#define R_GPEEFF_INTR0_CLR 0x350
#define R_GPAABB_INTR0_CLR 0x354
#define R_GPCCDD_INTR0_CLR 0x358
#define R_GPJTAGMS_INTR0_CLR 0x35c
#define R_GPAIO_INTR0_CLR 0x360
#define R_GPAB_INTR0_RAW 0x364
#define R_GPCD_INTR0_RAW 0x368
#define R_GPEF_INTR0_RAW 0x36c
#define R_GPGH_INTR0_RAW 0x370
#define R_GPIJ_INTR0_RAW 0x374
#define R_GPKL_INTR0_RAW 0x378
#define R_GPMN_INTR0_RAW 0x37c
#define R_GPOP_INTR0_RAW 0x380
#define R_GPQR_INTR0_RAW 0x384
#define R_GPST_INTR0_RAW 0x388
#define R_GPUV_INTR0_RAW 0x38c
#define R_GPWX_INTR0_RAW 0x390
#define R_GPYZ_INTR0_RAW 0x394
#define R_GPEEFF_INTR0_RAW 0x398
#define R_GPAABB_INTR0_RAW 0x39c
#define R_GPCCDD_INTR0_RAW 0x3a0
#define R_GPJTAGMS_INTR0_RAW 0x3a4
#define R_GPAIO_INTR0_RAW 0x3a8
#define R_GPAB_INTR0_STT 0x3ac
#define R_GPCD_INTR0_STT 0x3b0
#define R_GPEF_INTR0_STT 0x3b4
#define R_GPGH_INTR0_STT 0x3b8
#define R_GPIJ_INTR0_STT 0x3bc
#define R_GPKL_INTR0_STT 0x3c0
#define R_GPMN_INTR0_STT 0x3c4
#define R_GPOP_INTR0_STT 0x3c8
#define R_GPQR_INTR0_STT 0x3cc
#define R_GPST_INTR0_STT 0x3d0
#define R_GPUV_INTR0_STT 0x3d4
#define R_GPWX_INTR0_STT 0x3d8
#define R_GPYZ_INTR0_STT 0x3dc
#define R_GPEEFF_INTR0_STT 0x3e0
#define R_GPAABB_INTR0_STT 0x3e4
#define R_GPCCDD_INTR0_STT 0x3e8
#define R_GPJTAGMS_INTR0_STT 0x3ec
#define R_GPAIO_INTR0_STT 0x3f0
#define R_GPAB_INTR1_MSK 0x3f4
#define R_GPCD_INTR1_MSK 0x3f8
#define R_GPEF_INTR1_MSK 0x3fc
#define R_GPGH_INTR1_MSK 0x400
#define R_GPIJ_INTR1_MSK 0x404
#define R_GPKL_INTR1_MSK 0x408
#define R_GPMN_INTR1_MSK 0x40c
#define R_GPOP_INTR1_MSK 0x410
#define R_GPQR_INTR1_MSK 0x414
#define R_GPST_INTR1_MSK 0x418
#define R_GPUV_INTR1_MSK 0x41c
#define R_GPWX_INTR1_MSK 0x420
#define R_GPYZ_INTR1_MSK 0x424
#define R_GPEEFF_INTR1_MSK 0x428
#define R_GPAABB_INTR1_MSK 0x42c
#define R_GPCCDD_INTR1_MSK 0x430
#define R_GPJTAGMS_INTR1_MSK 0x434
#define R_GPAIO_INTR1_MSK 0x438
#define R_GPAB_INTR1_CLR 0x43c
#define R_GPCD_INTR1_CLR 0x440
#define R_GPEF_INTR1_CLR 0x444
#define R_GPGH_INTR1_CLR 0x448
#define R_GPIJ_INTR1_CLR 0x44c
#define R_GPKL_INTR1_CLR 0x450
#define R_GPMN_INTR1_CLR 0x454
#define R_GPOP_INTR1_CLR 0x458
#define R_GPQR_INTR1_CLR 0x45c
#define R_GPST_INTR1_CLR 0x460
#define R_GPUV_INTR1_CLR 0x464
#define R_GPWX_INTR1_CLR 0x468
#define R_GPYZ_INTR1_CLR 0x46c
#define R_GPEEFF_INTR1_CLR 0x470
#define R_GPAABB_INTR1_CLR 0x474
#define R_GPCCDD_INTR1_CLR 0x478
#define R_GPJTAGMS_INTR1_CLR 0x47c
#define R_GPAIO_INTR1_CLR 0x480
#define R_GPAB_INTR1_RAW 0x484
#define R_GPCD_INTR1_RAW 0x488
#define R_GPEF_INTR1_RAW 0x48c
#define R_GPGH_INTR1_RAW 0x490
#define R_GPIJ_INTR1_RAW 0x494
#define R_GPKL_INTR1_RAW 0x498
#define R_GPMN_INTR1_RAW 0x49c
#define R_GPOP_INTR1_RAW 0x4a0
#define R_GPQR_INTR1_RAW 0x4a4
#define R_GPST_INTR1_RAW 0x4a8
#define R_GPUV_INTR1_RAW 0x4ac
#define R_GPWX_INTR1_RAW 0x4b0
#define R_GPYZ_INTR1_RAW 0x4b4
#define R_GPEEFF_INTR1_RAW 0x4b8
#define R_GPAABB_INTR1_RAW 0x4bc
#define R_GPCCDD_INTR1_RAW 0x4c0
#define R_GPJTAGMS_INTR1_RAW 0x4c4
#define R_GPAIO_INTR1_RAW 0x4c8
#define R_GPAB_INTR1_STT 0x4cc
#define R_GPCD_INTR1_STT 0x4d0
#define R_GPEF_INTR1_STT 0x4d4
#define R_GPGH_INTR1_STT 0x4d8
#define R_GPIJ_INTR1_STT 0x4dc
#define R_GPKL_INTR1_STT 0x4e0
#define R_GPMN_INTR1_STT 0x4e4
#define R_GPOP_INTR1_STT 0x4e8
#define R_GPQR_INTR1_STT 0x4ec
#define R_GPST_INTR1_STT 0x4f0
#define R_GPUV_INTR1_STT 0x4f4
#define R_GPWX_INTR1_STT 0x4f8
#define R_GPYZ_INTR1_STT 0x4fc
#define R_GPEEFF_INTR1_STT 0x500
#define R_GPAABB_INTR1_STT 0x504
#define R_GPCCDD_INTR1_STT 0x508
#define R_GPJTAGMS_INTR1_STT 0x50c
#define R_GPAIO_INTR1_STT 0x510

/* Analog/EXTI/voltage/UART crossbar */
#define R_GPEYZ_AE 0x514
#define R_APB_EXTI0_INTR 0x518
#define R_APB_EXTI1_INTR 0x51c
#define R_APB_EXTI2_INTR 0x520
#define R_APB_EXTI3_INTR 0x524
#define R_GP_MD_LP_CTRL0 0x528
#define R_GP_MD_LP_CTRL1 0x52c
#define R_UART03_RX_MULTIPLEX_SEL 0x530
#define R_UART47_RX_MULTIPLEX_SEL 0x534
#define R_UART811_RX_MULTIPLEX_SEL 0x538
#define R_UART12_RX_MULTIPLEX_SEL 0x53c
#define R_UART03_TX_MULTIPLEX_SEL 0x540
#define R_UART47_TX_MULTIPLEX_SEL 0x544
#define R_UART811_TX_MULTIPLEX_SEL 0x548
#define R_UART1231_TX_MULTIPLEX_SEL 0x54c

typedef struct LSGPIORegBit {
    uint16_t off;
    uint8_t bit;
} LSGPIORegBit;

#define RB(o, b) { .off = (o), .bit = (b) }

/*
 * Per-pin register layout.  There is one entry for every pin, named after
 * the pin ("A0", "A1", ...).  Each entry carries the complete {offset, bit}
 * description of the pin, so a pin whose register layout differs from the
 * rest of its port can simply be written out differently.
 */
typedef struct LSGPIOLayout {
    const char *name;
    LSGPIORegBit o, oe, i, ie, ode, pu, pd;
    LSGPIORegBit func[5];
    LSGPIORegBit intr[2][4];   /* [bank][msk/clr/raw/stt] */
    uint8_t gpio_func;
} LSGPIOLayout;

/* Interrupt register kinds within LSGPIOLayout.intr[bank][kind]. */
enum {
    LS_INTR_MSK,
    LS_INTR_CLR,
    LS_INTR_RAW,
    LS_INTR_STT,
};

/*
 * One entry per pin.  Every attribute carries the pin's own {offset, bit},
 * so a pin whose layout differs from the rest of its port is simply written
 * out differently; there is no width/base/pin-map indirection.
 */
static const LSGPIOLayout ls_gpio_layouts[] = {
    {
        .name = "A0",
        .o = RB(R_GPABCD_O, 0), .oe = RB(R_GPABCD_OE, 0),
        .i = RB(R_GPABCD_I, 0), .ie = RB(R_GPABCD_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPABCD_PU, 0), .pd = RB(R_GPABCD_PD, 0),
        .func = { RB(R_FUNC1_ABCD_EN, 0), RB(R_FUNC2_ABCD_EN, 0),
                  RB(R_FUNC3_ABCD_EN, 0), RB(R_FUNC4_ABCD_EN, 0),
                  RB(R_FUNC5_ABCD_EN, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 0), RB(R_GPAB_INTR0_CLR, 0),
                    RB(R_GPAB_INTR0_RAW, 0), RB(R_GPAB_INTR0_STT, 0) },
            [1] = { RB(R_GPAB_INTR1_MSK, 0), RB(R_GPAB_INTR1_CLR, 0),
                    RB(R_GPAB_INTR1_RAW, 0), RB(R_GPAB_INTR1_STT, 0) },
        },
    },

    {
        .name = "A1",
        .o = RB(R_GPABCD_O, 1), .oe = RB(R_GPABCD_OE, 1),
        .i = RB(R_GPABCD_I, 1), .ie = RB(R_GPABCD_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPABCD_PU, 1), .pd = RB(R_GPABCD_PD, 1),
        .func = { RB(R_FUNC1_ABCD_EN, 1), RB(R_FUNC2_ABCD_EN, 1),
                  RB(R_FUNC3_ABCD_EN, 1), RB(R_FUNC4_ABCD_EN, 1),
                  RB(R_FUNC5_ABCD_EN, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 1), RB(R_GPAB_INTR0_CLR, 1),
                    RB(R_GPAB_INTR0_RAW, 1), RB(R_GPAB_INTR0_STT, 1) },
            [1] = { RB(R_GPAB_INTR1_MSK, 1), RB(R_GPAB_INTR1_CLR, 1),
                    RB(R_GPAB_INTR1_RAW, 1), RB(R_GPAB_INTR1_STT, 1) },
        },
    },

    {
        .name = "A2",
        .o = RB(R_GPABCD_O, 2), .oe = RB(R_GPABCD_OE, 2),
        .i = RB(R_GPABCD_I, 2), .ie = RB(R_GPABCD_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPABCD_PU, 2), .pd = RB(R_GPABCD_PD, 2),
        .func = { RB(R_FUNC1_ABCD_EN, 2), RB(R_FUNC2_ABCD_EN, 2),
                  RB(R_FUNC3_ABCD_EN, 2), RB(R_FUNC4_ABCD_EN, 2),
                  RB(R_FUNC5_ABCD_EN, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 2), RB(R_GPAB_INTR0_CLR, 2),
                    RB(R_GPAB_INTR0_RAW, 2), RB(R_GPAB_INTR0_STT, 2) },
            [1] = { RB(R_GPAB_INTR1_MSK, 2), RB(R_GPAB_INTR1_CLR, 2),
                    RB(R_GPAB_INTR1_RAW, 2), RB(R_GPAB_INTR1_STT, 2) },
        },
    },

    {
        .name = "A3",
        .o = RB(R_GPABCD_O, 3), .oe = RB(R_GPABCD_OE, 3),
        .i = RB(R_GPABCD_I, 3), .ie = RB(R_GPABCD_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPABCD_PU, 3), .pd = RB(R_GPABCD_PD, 3),
        .func = { RB(R_FUNC1_ABCD_EN, 3), RB(R_FUNC2_ABCD_EN, 3),
                  RB(R_FUNC3_ABCD_EN, 3), RB(R_FUNC4_ABCD_EN, 3),
                  RB(R_FUNC5_ABCD_EN, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 3), RB(R_GPAB_INTR0_CLR, 3),
                    RB(R_GPAB_INTR0_RAW, 3), RB(R_GPAB_INTR0_STT, 3) },
            [1] = { RB(R_GPAB_INTR1_MSK, 3), RB(R_GPAB_INTR1_CLR, 3),
                    RB(R_GPAB_INTR1_RAW, 3), RB(R_GPAB_INTR1_STT, 3) },
        },
    },

    {
        .name = "A4",
        .o = RB(R_GPABCD_O, 4), .oe = RB(R_GPABCD_OE, 4),
        .i = RB(R_GPABCD_I, 4), .ie = RB(R_GPABCD_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPABCD_PU, 4), .pd = RB(R_GPABCD_PD, 4),
        .func = { RB(R_FUNC1_ABCD_EN, 4), RB(R_FUNC2_ABCD_EN, 4),
                  RB(R_FUNC3_ABCD_EN, 4), RB(R_FUNC4_ABCD_EN, 4),
                  RB(R_FUNC5_ABCD_EN, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 4), RB(R_GPAB_INTR0_CLR, 4),
                    RB(R_GPAB_INTR0_RAW, 4), RB(R_GPAB_INTR0_STT, 4) },
            [1] = { RB(R_GPAB_INTR1_MSK, 4), RB(R_GPAB_INTR1_CLR, 4),
                    RB(R_GPAB_INTR1_RAW, 4), RB(R_GPAB_INTR1_STT, 4) },
        },
    },

    {
        .name = "A5",
        .o = RB(R_GPABCD_O, 5), .oe = RB(R_GPABCD_OE, 5),
        .i = RB(R_GPABCD_I, 5), .ie = RB(R_GPABCD_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPABCD_PU, 5), .pd = RB(R_GPABCD_PD, 5),
        .func = { RB(R_FUNC1_ABCD_EN, 5), RB(R_FUNC2_ABCD_EN, 5),
                  RB(R_FUNC3_ABCD_EN, 5), RB(R_FUNC4_ABCD_EN, 5),
                  RB(R_FUNC5_ABCD_EN, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 5), RB(R_GPAB_INTR0_CLR, 5),
                    RB(R_GPAB_INTR0_RAW, 5), RB(R_GPAB_INTR0_STT, 5) },
            [1] = { RB(R_GPAB_INTR1_MSK, 5), RB(R_GPAB_INTR1_CLR, 5),
                    RB(R_GPAB_INTR1_RAW, 5), RB(R_GPAB_INTR1_STT, 5) },
        },
    },

    {
        .name = "A6",
        .o = RB(R_GPABCD_O, 6), .oe = RB(R_GPABCD_OE, 6),
        .i = RB(R_GPABCD_I, 6), .ie = RB(R_GPABCD_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPABCD_PU, 6), .pd = RB(R_GPABCD_PD, 6),
        .func = { RB(R_FUNC1_ABCD_EN, 6), RB(R_FUNC2_ABCD_EN, 6),
                  RB(R_FUNC3_ABCD_EN, 6), RB(R_FUNC4_ABCD_EN, 6),
                  RB(R_FUNC5_ABCD_EN, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 6), RB(R_GPAB_INTR0_CLR, 6),
                    RB(R_GPAB_INTR0_RAW, 6), RB(R_GPAB_INTR0_STT, 6) },
            [1] = { RB(R_GPAB_INTR1_MSK, 6), RB(R_GPAB_INTR1_CLR, 6),
                    RB(R_GPAB_INTR1_RAW, 6), RB(R_GPAB_INTR1_STT, 6) },
        },
    },

    {
        .name = "A7",
        .o = RB(R_GPABCD_O, 7), .oe = RB(R_GPABCD_OE, 7),
        .i = RB(R_GPABCD_I, 7), .ie = RB(R_GPABCD_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPABCD_PU, 7), .pd = RB(R_GPABCD_PD, 7),
        .func = { RB(R_FUNC1_ABCD_EN, 7), RB(R_FUNC2_ABCD_EN, 7),
                  RB(R_FUNC3_ABCD_EN, 7), RB(R_FUNC4_ABCD_EN, 7),
                  RB(R_FUNC5_ABCD_EN, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 7), RB(R_GPAB_INTR0_CLR, 7),
                    RB(R_GPAB_INTR0_RAW, 7), RB(R_GPAB_INTR0_STT, 7) },
            [1] = { RB(R_GPAB_INTR1_MSK, 7), RB(R_GPAB_INTR1_CLR, 7),
                    RB(R_GPAB_INTR1_RAW, 7), RB(R_GPAB_INTR1_STT, 7) },
        },
    },

    {
        .name = "B0",
        .o = RB(R_GPABCD_O, 8), .oe = RB(R_GPABCD_OE, 8),
        .i = RB(R_GPABCD_I, 8), .ie = RB(R_GPABCD_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPABCD_PU, 8), .pd = RB(R_GPABCD_PD, 8),
        .func = { RB(R_FUNC1_ABCD_EN, 8), RB(NO_REG, 8),
                  RB(R_FUNC3_ABCD_EN, 8), RB(NO_REG, 8),
                  RB(R_FUNC5_ABCD_EN, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 16), RB(R_GPAB_INTR0_CLR, 16),
                    RB(R_GPAB_INTR0_RAW, 16), RB(R_GPAB_INTR0_STT, 16) },
            [1] = { RB(R_GPAB_INTR1_MSK, 16), RB(R_GPAB_INTR1_CLR, 16),
                    RB(R_GPAB_INTR1_RAW, 16), RB(R_GPAB_INTR1_STT, 16) },
        },
    },

    {
        .name = "B1",
        .o = RB(R_GPABCD_O, 9), .oe = RB(R_GPABCD_OE, 9),
        .i = RB(R_GPABCD_I, 9), .ie = RB(R_GPABCD_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPABCD_PU, 9), .pd = RB(R_GPABCD_PD, 9),
        .func = { RB(R_FUNC1_ABCD_EN, 9), RB(NO_REG, 9),
                  RB(R_FUNC3_ABCD_EN, 9), RB(NO_REG, 9),
                  RB(R_FUNC5_ABCD_EN, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 17), RB(R_GPAB_INTR0_CLR, 17),
                    RB(R_GPAB_INTR0_RAW, 17), RB(R_GPAB_INTR0_STT, 17) },
            [1] = { RB(R_GPAB_INTR1_MSK, 17), RB(R_GPAB_INTR1_CLR, 17),
                    RB(R_GPAB_INTR1_RAW, 17), RB(R_GPAB_INTR1_STT, 17) },
        },
    },

    {
        .name = "B2",
        .o = RB(R_GPABCD_O, 10), .oe = RB(R_GPABCD_OE, 10),
        .i = RB(R_GPABCD_I, 10), .ie = RB(R_GPABCD_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPABCD_PU, 10), .pd = RB(R_GPABCD_PD, 10),
        .func = { RB(R_FUNC1_ABCD_EN, 10), RB(NO_REG, 10),
                  RB(R_FUNC3_ABCD_EN, 10), RB(NO_REG, 10),
                  RB(R_FUNC5_ABCD_EN, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 18), RB(R_GPAB_INTR0_CLR, 18),
                    RB(R_GPAB_INTR0_RAW, 18), RB(R_GPAB_INTR0_STT, 18) },
            [1] = { RB(R_GPAB_INTR1_MSK, 18), RB(R_GPAB_INTR1_CLR, 18),
                    RB(R_GPAB_INTR1_RAW, 18), RB(R_GPAB_INTR1_STT, 18) },
        },
    },

    {
        .name = "B3",
        .o = RB(R_GPABCD_O, 11), .oe = RB(R_GPABCD_OE, 11),
        .i = RB(R_GPABCD_I, 11), .ie = RB(R_GPABCD_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPABCD_PU, 11), .pd = RB(R_GPABCD_PD, 11),
        .func = { RB(R_FUNC1_ABCD_EN, 11), RB(NO_REG, 11),
                  RB(R_FUNC3_ABCD_EN, 11), RB(NO_REG, 11),
                  RB(R_FUNC5_ABCD_EN, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 19), RB(R_GPAB_INTR0_CLR, 19),
                    RB(R_GPAB_INTR0_RAW, 19), RB(R_GPAB_INTR0_STT, 19) },
            [1] = { RB(R_GPAB_INTR1_MSK, 19), RB(R_GPAB_INTR1_CLR, 19),
                    RB(R_GPAB_INTR1_RAW, 19), RB(R_GPAB_INTR1_STT, 19) },
        },
    },

    {
        .name = "B4",
        .o = RB(R_GPABCD_O, 12), .oe = RB(R_GPABCD_OE, 12),
        .i = RB(R_GPABCD_I, 12), .ie = RB(R_GPABCD_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPABCD_PU, 12), .pd = RB(R_GPABCD_PD, 12),
        .func = { RB(R_FUNC1_ABCD_EN, 12), RB(NO_REG, 12),
                  RB(R_FUNC3_ABCD_EN, 12), RB(NO_REG, 12),
                  RB(R_FUNC5_ABCD_EN, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 20), RB(R_GPAB_INTR0_CLR, 20),
                    RB(R_GPAB_INTR0_RAW, 20), RB(R_GPAB_INTR0_STT, 20) },
            [1] = { RB(R_GPAB_INTR1_MSK, 20), RB(R_GPAB_INTR1_CLR, 20),
                    RB(R_GPAB_INTR1_RAW, 20), RB(R_GPAB_INTR1_STT, 20) },
        },
    },

    {
        .name = "B5",
        .o = RB(R_GPABCD_O, 13), .oe = RB(R_GPABCD_OE, 13),
        .i = RB(R_GPABCD_I, 13), .ie = RB(R_GPABCD_IE, 13),
        .ode = RB(NO_REG, 13),
        .pu = RB(R_GPABCD_PU, 13), .pd = RB(R_GPABCD_PD, 13),
        .func = { RB(R_FUNC1_ABCD_EN, 13), RB(NO_REG, 13),
                  RB(R_FUNC3_ABCD_EN, 13), RB(NO_REG, 13),
                  RB(R_FUNC5_ABCD_EN, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 21), RB(R_GPAB_INTR0_CLR, 21),
                    RB(R_GPAB_INTR0_RAW, 21), RB(R_GPAB_INTR0_STT, 21) },
            [1] = { RB(R_GPAB_INTR1_MSK, 21), RB(R_GPAB_INTR1_CLR, 21),
                    RB(R_GPAB_INTR1_RAW, 21), RB(R_GPAB_INTR1_STT, 21) },
        },
    },

    {
        .name = "B6",
        .o = RB(R_GPABCD_O, 14), .oe = RB(R_GPABCD_OE, 14),
        .i = RB(R_GPABCD_I, 14), .ie = RB(R_GPABCD_IE, 14),
        .ode = RB(NO_REG, 14),
        .pu = RB(R_GPABCD_PU, 14), .pd = RB(R_GPABCD_PD, 14),
        .func = { RB(R_FUNC1_ABCD_EN, 14), RB(NO_REG, 14),
                  RB(R_FUNC3_ABCD_EN, 14), RB(NO_REG, 14),
                  RB(R_FUNC5_ABCD_EN, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 22), RB(R_GPAB_INTR0_CLR, 22),
                    RB(R_GPAB_INTR0_RAW, 22), RB(R_GPAB_INTR0_STT, 22) },
            [1] = { RB(R_GPAB_INTR1_MSK, 22), RB(R_GPAB_INTR1_CLR, 22),
                    RB(R_GPAB_INTR1_RAW, 22), RB(R_GPAB_INTR1_STT, 22) },
        },
    },

    {
        .name = "B7",
        .o = RB(R_GPABCD_O, 15), .oe = RB(R_GPABCD_OE, 15),
        .i = RB(R_GPABCD_I, 15), .ie = RB(R_GPABCD_IE, 15),
        .ode = RB(NO_REG, 15),
        .pu = RB(R_GPABCD_PU, 15), .pd = RB(R_GPABCD_PD, 15),
        .func = { RB(R_FUNC1_ABCD_EN, 15), RB(NO_REG, 15),
                  RB(R_FUNC3_ABCD_EN, 15), RB(NO_REG, 15),
                  RB(R_FUNC5_ABCD_EN, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAB_INTR0_MSK, 23), RB(R_GPAB_INTR0_CLR, 23),
                    RB(R_GPAB_INTR0_RAW, 23), RB(R_GPAB_INTR0_STT, 23) },
            [1] = { RB(R_GPAB_INTR1_MSK, 23), RB(R_GPAB_INTR1_CLR, 23),
                    RB(R_GPAB_INTR1_RAW, 23), RB(R_GPAB_INTR1_STT, 23) },
        },
    },

    {
        .name = "C0",
        .o = RB(R_GPABCD_O, 16), .oe = RB(R_GPABCD_OE, 16),
        .i = RB(R_GPABCD_I, 16), .ie = RB(R_GPABCD_IE, 16),
        .ode = RB(NO_REG, 16),
        .pu = RB(R_GPABCD_PU, 16), .pd = RB(R_GPABCD_PD, 16),
        .func = { RB(R_FUNC1_ABCD_EN, 16), RB(R_FUNC2_ABCD_EN, 16),
                  RB(R_FUNC3_ABCD_EN, 16), RB(R_FUNC4_ABCD_EN, 16),
                  RB(R_FUNC5_ABCD_EN, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 0), RB(R_GPCD_INTR0_CLR, 0),
                    RB(R_GPCD_INTR0_RAW, 0), RB(R_GPCD_INTR0_STT, 0) },
            [1] = { RB(R_GPCD_INTR1_MSK, 0), RB(R_GPCD_INTR1_CLR, 0),
                    RB(R_GPCD_INTR1_RAW, 0), RB(R_GPCD_INTR1_STT, 0) },
        },
    },

    {
        .name = "C1",
        .o = RB(R_GPABCD_O, 17), .oe = RB(R_GPABCD_OE, 17),
        .i = RB(R_GPABCD_I, 17), .ie = RB(R_GPABCD_IE, 17),
        .ode = RB(NO_REG, 17),
        .pu = RB(R_GPABCD_PU, 17), .pd = RB(R_GPABCD_PD, 17),
        .func = { RB(R_FUNC1_ABCD_EN, 17), RB(R_FUNC2_ABCD_EN, 17),
                  RB(R_FUNC3_ABCD_EN, 17), RB(R_FUNC4_ABCD_EN, 17),
                  RB(R_FUNC5_ABCD_EN, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 1), RB(R_GPCD_INTR0_CLR, 1),
                    RB(R_GPCD_INTR0_RAW, 1), RB(R_GPCD_INTR0_STT, 1) },
            [1] = { RB(R_GPCD_INTR1_MSK, 1), RB(R_GPCD_INTR1_CLR, 1),
                    RB(R_GPCD_INTR1_RAW, 1), RB(R_GPCD_INTR1_STT, 1) },
        },
    },

    {
        .name = "C2",
        .o = RB(R_GPABCD_O, 18), .oe = RB(R_GPABCD_OE, 18),
        .i = RB(R_GPABCD_I, 18), .ie = RB(R_GPABCD_IE, 18),
        .ode = RB(NO_REG, 18),
        .pu = RB(R_GPABCD_PU, 18), .pd = RB(R_GPABCD_PD, 18),
        .func = { RB(R_FUNC1_ABCD_EN, 18), RB(R_FUNC2_ABCD_EN, 18),
                  RB(R_FUNC3_ABCD_EN, 18), RB(R_FUNC4_ABCD_EN, 18),
                  RB(R_FUNC5_ABCD_EN, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 2), RB(R_GPCD_INTR0_CLR, 2),
                    RB(R_GPCD_INTR0_RAW, 2), RB(R_GPCD_INTR0_STT, 2) },
            [1] = { RB(R_GPCD_INTR1_MSK, 2), RB(R_GPCD_INTR1_CLR, 2),
                    RB(R_GPCD_INTR1_RAW, 2), RB(R_GPCD_INTR1_STT, 2) },
        },
    },

    {
        .name = "C3",
        .o = RB(R_GPABCD_O, 19), .oe = RB(R_GPABCD_OE, 19),
        .i = RB(R_GPABCD_I, 19), .ie = RB(R_GPABCD_IE, 19),
        .ode = RB(NO_REG, 19),
        .pu = RB(R_GPABCD_PU, 19), .pd = RB(R_GPABCD_PD, 19),
        .func = { RB(R_FUNC1_ABCD_EN, 19), RB(R_FUNC2_ABCD_EN, 19),
                  RB(R_FUNC3_ABCD_EN, 19), RB(R_FUNC4_ABCD_EN, 19),
                  RB(R_FUNC5_ABCD_EN, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 3), RB(R_GPCD_INTR0_CLR, 3),
                    RB(R_GPCD_INTR0_RAW, 3), RB(R_GPCD_INTR0_STT, 3) },
            [1] = { RB(R_GPCD_INTR1_MSK, 3), RB(R_GPCD_INTR1_CLR, 3),
                    RB(R_GPCD_INTR1_RAW, 3), RB(R_GPCD_INTR1_STT, 3) },
        },
    },

    {
        .name = "C4",
        .o = RB(R_GPABCD_O, 20), .oe = RB(R_GPABCD_OE, 20),
        .i = RB(R_GPABCD_I, 20), .ie = RB(R_GPABCD_IE, 20),
        .ode = RB(NO_REG, 20),
        .pu = RB(R_GPABCD_PU, 20), .pd = RB(R_GPABCD_PD, 20),
        .func = { RB(R_FUNC1_ABCD_EN, 20), RB(R_FUNC2_ABCD_EN, 20),
                  RB(R_FUNC3_ABCD_EN, 20), RB(R_FUNC4_ABCD_EN, 20),
                  RB(R_FUNC5_ABCD_EN, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 4), RB(R_GPCD_INTR0_CLR, 4),
                    RB(R_GPCD_INTR0_RAW, 4), RB(R_GPCD_INTR0_STT, 4) },
            [1] = { RB(R_GPCD_INTR1_MSK, 4), RB(R_GPCD_INTR1_CLR, 4),
                    RB(R_GPCD_INTR1_RAW, 4), RB(R_GPCD_INTR1_STT, 4) },
        },
    },

    {
        .name = "C5",
        .o = RB(R_GPABCD_O, 21), .oe = RB(R_GPABCD_OE, 21),
        .i = RB(R_GPABCD_I, 21), .ie = RB(R_GPABCD_IE, 21),
        .ode = RB(NO_REG, 21),
        .pu = RB(R_GPABCD_PU, 21), .pd = RB(R_GPABCD_PD, 21),
        .func = { RB(R_FUNC1_ABCD_EN, 21), RB(R_FUNC2_ABCD_EN, 21),
                  RB(R_FUNC3_ABCD_EN, 21), RB(R_FUNC4_ABCD_EN, 21),
                  RB(R_FUNC5_ABCD_EN, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 5), RB(R_GPCD_INTR0_CLR, 5),
                    RB(R_GPCD_INTR0_RAW, 5), RB(R_GPCD_INTR0_STT, 5) },
            [1] = { RB(R_GPCD_INTR1_MSK, 5), RB(R_GPCD_INTR1_CLR, 5),
                    RB(R_GPCD_INTR1_RAW, 5), RB(R_GPCD_INTR1_STT, 5) },
        },
    },

    {
        .name = "C6",
        .o = RB(R_GPABCD_O, 22), .oe = RB(R_GPABCD_OE, 22),
        .i = RB(R_GPABCD_I, 22), .ie = RB(R_GPABCD_IE, 22),
        .ode = RB(NO_REG, 22),
        .pu = RB(R_GPABCD_PU, 22), .pd = RB(R_GPABCD_PD, 22),
        .func = { RB(R_FUNC1_ABCD_EN, 22), RB(R_FUNC2_ABCD_EN, 22),
                  RB(R_FUNC3_ABCD_EN, 22), RB(R_FUNC4_ABCD_EN, 22),
                  RB(R_FUNC5_ABCD_EN, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 6), RB(R_GPCD_INTR0_CLR, 6),
                    RB(R_GPCD_INTR0_RAW, 6), RB(R_GPCD_INTR0_STT, 6) },
            [1] = { RB(R_GPCD_INTR1_MSK, 6), RB(R_GPCD_INTR1_CLR, 6),
                    RB(R_GPCD_INTR1_RAW, 6), RB(R_GPCD_INTR1_STT, 6) },
        },
    },

    {
        .name = "C7",
        .o = RB(R_GPABCD_O, 23), .oe = RB(R_GPABCD_OE, 23),
        .i = RB(R_GPABCD_I, 23), .ie = RB(R_GPABCD_IE, 23),
        .ode = RB(NO_REG, 23),
        .pu = RB(R_GPABCD_PU, 23), .pd = RB(R_GPABCD_PD, 23),
        .func = { RB(R_FUNC1_ABCD_EN, 23), RB(R_FUNC2_ABCD_EN, 23),
                  RB(R_FUNC3_ABCD_EN, 23), RB(R_FUNC4_ABCD_EN, 23),
                  RB(R_FUNC5_ABCD_EN, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 7), RB(R_GPCD_INTR0_CLR, 7),
                    RB(R_GPCD_INTR0_RAW, 7), RB(R_GPCD_INTR0_STT, 7) },
            [1] = { RB(R_GPCD_INTR1_MSK, 7), RB(R_GPCD_INTR1_CLR, 7),
                    RB(R_GPCD_INTR1_RAW, 7), RB(R_GPCD_INTR1_STT, 7) },
        },
    },

    {
        .name = "D0",
        .o = RB(R_GPABCD_O, 24), .oe = RB(R_GPABCD_OE, 24),
        .i = RB(R_GPABCD_I, 24), .ie = RB(R_GPABCD_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPABCD_PU, 24), .pd = RB(R_GPABCD_PD, 24),
        .func = { RB(R_FUNC1_ABCD_EN, 24), RB(NO_REG, 24),
                  RB(R_FUNC3_ABCD_EN, 24), RB(NO_REG, 24),
                  RB(R_FUNC5_ABCD_EN, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 16), RB(R_GPCD_INTR0_CLR, 16),
                    RB(R_GPCD_INTR0_RAW, 16), RB(R_GPCD_INTR0_STT, 16) },
            [1] = { RB(R_GPCD_INTR1_MSK, 16), RB(R_GPCD_INTR1_CLR, 16),
                    RB(R_GPCD_INTR1_RAW, 16), RB(R_GPCD_INTR1_STT, 16) },
        },
    },

    {
        .name = "D1",
        .o = RB(R_GPABCD_O, 25), .oe = RB(R_GPABCD_OE, 25),
        .i = RB(R_GPABCD_I, 25), .ie = RB(R_GPABCD_IE, 25),
        .ode = RB(NO_REG, 25),
        .pu = RB(R_GPABCD_PU, 25), .pd = RB(R_GPABCD_PD, 25),
        .func = { RB(R_FUNC1_ABCD_EN, 25), RB(NO_REG, 25),
                  RB(R_FUNC3_ABCD_EN, 25), RB(NO_REG, 25),
                  RB(R_FUNC5_ABCD_EN, 25) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 17), RB(R_GPCD_INTR0_CLR, 17),
                    RB(R_GPCD_INTR0_RAW, 17), RB(R_GPCD_INTR0_STT, 17) },
            [1] = { RB(R_GPCD_INTR1_MSK, 17), RB(R_GPCD_INTR1_CLR, 17),
                    RB(R_GPCD_INTR1_RAW, 17), RB(R_GPCD_INTR1_STT, 17) },
        },
    },

    {
        .name = "D2",
        .o = RB(R_GPABCD_O, 26), .oe = RB(R_GPABCD_OE, 26),
        .i = RB(R_GPABCD_I, 26), .ie = RB(R_GPABCD_IE, 26),
        .ode = RB(NO_REG, 26),
        .pu = RB(R_GPABCD_PU, 26), .pd = RB(R_GPABCD_PD, 26),
        .func = { RB(R_FUNC1_ABCD_EN, 26), RB(NO_REG, 26),
                  RB(R_FUNC3_ABCD_EN, 26), RB(NO_REG, 26),
                  RB(R_FUNC5_ABCD_EN, 26) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 18), RB(R_GPCD_INTR0_CLR, 18),
                    RB(R_GPCD_INTR0_RAW, 18), RB(R_GPCD_INTR0_STT, 18) },
            [1] = { RB(R_GPCD_INTR1_MSK, 18), RB(R_GPCD_INTR1_CLR, 18),
                    RB(R_GPCD_INTR1_RAW, 18), RB(R_GPCD_INTR1_STT, 18) },
        },
    },

    {
        .name = "D3",
        .o = RB(R_GPABCD_O, 27), .oe = RB(R_GPABCD_OE, 27),
        .i = RB(R_GPABCD_I, 27), .ie = RB(R_GPABCD_IE, 27),
        .ode = RB(NO_REG, 27),
        .pu = RB(R_GPABCD_PU, 27), .pd = RB(R_GPABCD_PD, 27),
        .func = { RB(R_FUNC1_ABCD_EN, 27), RB(NO_REG, 27),
                  RB(R_FUNC3_ABCD_EN, 27), RB(NO_REG, 27),
                  RB(R_FUNC5_ABCD_EN, 27) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 19), RB(R_GPCD_INTR0_CLR, 19),
                    RB(R_GPCD_INTR0_RAW, 19), RB(R_GPCD_INTR0_STT, 19) },
            [1] = { RB(R_GPCD_INTR1_MSK, 19), RB(R_GPCD_INTR1_CLR, 19),
                    RB(R_GPCD_INTR1_RAW, 19), RB(R_GPCD_INTR1_STT, 19) },
        },
    },

    {
        .name = "D4",
        .o = RB(R_GPABCD_O, 28), .oe = RB(R_GPABCD_OE, 28),
        .i = RB(R_GPABCD_I, 28), .ie = RB(R_GPABCD_IE, 28),
        .ode = RB(NO_REG, 28),
        .pu = RB(R_GPABCD_PU, 28), .pd = RB(R_GPABCD_PD, 28),
        .func = { RB(R_FUNC1_ABCD_EN, 28), RB(NO_REG, 28),
                  RB(R_FUNC3_ABCD_EN, 28), RB(NO_REG, 28),
                  RB(R_FUNC5_ABCD_EN, 28) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 20), RB(R_GPCD_INTR0_CLR, 20),
                    RB(R_GPCD_INTR0_RAW, 20), RB(R_GPCD_INTR0_STT, 20) },
            [1] = { RB(R_GPCD_INTR1_MSK, 20), RB(R_GPCD_INTR1_CLR, 20),
                    RB(R_GPCD_INTR1_RAW, 20), RB(R_GPCD_INTR1_STT, 20) },
        },
    },

    {
        .name = "D5",
        .o = RB(R_GPABCD_O, 29), .oe = RB(R_GPABCD_OE, 29),
        .i = RB(R_GPABCD_I, 29), .ie = RB(R_GPABCD_IE, 29),
        .ode = RB(NO_REG, 29),
        .pu = RB(R_GPABCD_PU, 29), .pd = RB(R_GPABCD_PD, 29),
        .func = { RB(R_FUNC1_ABCD_EN, 29), RB(NO_REG, 29),
                  RB(R_FUNC3_ABCD_EN, 29), RB(NO_REG, 29),
                  RB(R_FUNC5_ABCD_EN, 29) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 21), RB(R_GPCD_INTR0_CLR, 21),
                    RB(R_GPCD_INTR0_RAW, 21), RB(R_GPCD_INTR0_STT, 21) },
            [1] = { RB(R_GPCD_INTR1_MSK, 21), RB(R_GPCD_INTR1_CLR, 21),
                    RB(R_GPCD_INTR1_RAW, 21), RB(R_GPCD_INTR1_STT, 21) },
        },
    },

    {
        .name = "D6",
        .o = RB(R_GPABCD_O, 30), .oe = RB(R_GPABCD_OE, 30),
        .i = RB(R_GPABCD_I, 30), .ie = RB(R_GPABCD_IE, 30),
        .ode = RB(NO_REG, 30),
        .pu = RB(R_GPABCD_PU, 30), .pd = RB(R_GPABCD_PD, 30),
        .func = { RB(R_FUNC1_ABCD_EN, 30), RB(NO_REG, 30),
                  RB(R_FUNC3_ABCD_EN, 30), RB(NO_REG, 30),
                  RB(R_FUNC5_ABCD_EN, 30) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 22), RB(R_GPCD_INTR0_CLR, 22),
                    RB(R_GPCD_INTR0_RAW, 22), RB(R_GPCD_INTR0_STT, 22) },
            [1] = { RB(R_GPCD_INTR1_MSK, 22), RB(R_GPCD_INTR1_CLR, 22),
                    RB(R_GPCD_INTR1_RAW, 22), RB(R_GPCD_INTR1_STT, 22) },
        },
    },

    {
        .name = "D7",
        .o = RB(R_GPABCD_O, 31), .oe = RB(R_GPABCD_OE, 31),
        .i = RB(R_GPABCD_I, 31), .ie = RB(R_GPABCD_IE, 31),
        .ode = RB(NO_REG, 31),
        .pu = RB(R_GPABCD_PU, 31), .pd = RB(R_GPABCD_PD, 31),
        .func = { RB(R_FUNC1_ABCD_EN, 31), RB(NO_REG, 31),
                  RB(R_FUNC3_ABCD_EN, 31), RB(NO_REG, 31),
                  RB(R_FUNC5_ABCD_EN, 31) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCD_INTR0_MSK, 23), RB(R_GPCD_INTR0_CLR, 23),
                    RB(R_GPCD_INTR0_RAW, 23), RB(R_GPCD_INTR0_STT, 23) },
            [1] = { RB(R_GPCD_INTR1_MSK, 23), RB(R_GPCD_INTR1_CLR, 23),
                    RB(R_GPCD_INTR1_RAW, 23), RB(R_GPCD_INTR1_STT, 23) },
        },
    },

    {
        .name = "E0",
        .o = RB(R_GPEFGH_O, 0), .oe = RB(R_GPEFGH_OE, 0),
        .i = RB(R_GPEFGH_I, 0), .ie = RB(R_GPEFGH_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPEFGH_PU, 0), .pd = RB(R_GPEFGH_PD, 0),
        .func = { RB(R_FUNC1_EFGH_EN, 0), RB(R_FUNC2_EFGH_EN, 0),
                  RB(NO_REG, 0), RB(NO_REG, 0),
                  RB(NO_REG, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 0), RB(R_GPEF_INTR0_CLR, 0),
                    RB(R_GPEF_INTR0_RAW, 0), RB(R_GPEF_INTR0_STT, 0) },
            [1] = { RB(R_GPEF_INTR1_MSK, 0), RB(R_GPEF_INTR1_CLR, 0),
                    RB(R_GPEF_INTR1_RAW, 0), RB(R_GPEF_INTR1_STT, 0) },
        },
    },

    {
        .name = "E1",
        .o = RB(R_GPEFGH_O, 1), .oe = RB(R_GPEFGH_OE, 1),
        .i = RB(R_GPEFGH_I, 1), .ie = RB(R_GPEFGH_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPEFGH_PU, 1), .pd = RB(R_GPEFGH_PD, 1),
        .func = { RB(R_FUNC1_EFGH_EN, 1), RB(R_FUNC2_EFGH_EN, 1),
                  RB(NO_REG, 1), RB(NO_REG, 1),
                  RB(NO_REG, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 1), RB(R_GPEF_INTR0_CLR, 1),
                    RB(R_GPEF_INTR0_RAW, 1), RB(R_GPEF_INTR0_STT, 1) },
            [1] = { RB(R_GPEF_INTR1_MSK, 1), RB(R_GPEF_INTR1_CLR, 1),
                    RB(R_GPEF_INTR1_RAW, 1), RB(R_GPEF_INTR1_STT, 1) },
        },
    },

    {
        .name = "E2",
        .o = RB(R_GPEFGH_O, 2), .oe = RB(R_GPEFGH_OE, 2),
        .i = RB(R_GPEFGH_I, 2), .ie = RB(R_GPEFGH_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPEFGH_PU, 2), .pd = RB(R_GPEFGH_PD, 2),
        .func = { RB(R_FUNC1_EFGH_EN, 2), RB(R_FUNC2_EFGH_EN, 2),
                  RB(NO_REG, 2), RB(NO_REG, 2),
                  RB(NO_REG, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 2), RB(R_GPEF_INTR0_CLR, 2),
                    RB(R_GPEF_INTR0_RAW, 2), RB(R_GPEF_INTR0_STT, 2) },
            [1] = { RB(R_GPEF_INTR1_MSK, 2), RB(R_GPEF_INTR1_CLR, 2),
                    RB(R_GPEF_INTR1_RAW, 2), RB(R_GPEF_INTR1_STT, 2) },
        },
    },

    {
        .name = "E3",
        .o = RB(R_GPEFGH_O, 3), .oe = RB(R_GPEFGH_OE, 3),
        .i = RB(R_GPEFGH_I, 3), .ie = RB(R_GPEFGH_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPEFGH_PU, 3), .pd = RB(R_GPEFGH_PD, 3),
        .func = { RB(R_FUNC1_EFGH_EN, 3), RB(R_FUNC2_EFGH_EN, 3),
                  RB(NO_REG, 3), RB(NO_REG, 3),
                  RB(NO_REG, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 3), RB(R_GPEF_INTR0_CLR, 3),
                    RB(R_GPEF_INTR0_RAW, 3), RB(R_GPEF_INTR0_STT, 3) },
            [1] = { RB(R_GPEF_INTR1_MSK, 3), RB(R_GPEF_INTR1_CLR, 3),
                    RB(R_GPEF_INTR1_RAW, 3), RB(R_GPEF_INTR1_STT, 3) },
        },
    },

    {
        .name = "E4",
        .o = RB(R_GPEFGH_O, 4), .oe = RB(R_GPEFGH_OE, 4),
        .i = RB(R_GPEFGH_I, 4), .ie = RB(R_GPEFGH_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPEFGH_PU, 4), .pd = RB(R_GPEFGH_PD, 4),
        .func = { RB(R_FUNC1_EFGH_EN, 4), RB(R_FUNC2_EFGH_EN, 4),
                  RB(NO_REG, 4), RB(NO_REG, 4),
                  RB(NO_REG, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 4), RB(R_GPEF_INTR0_CLR, 4),
                    RB(R_GPEF_INTR0_RAW, 4), RB(R_GPEF_INTR0_STT, 4) },
            [1] = { RB(R_GPEF_INTR1_MSK, 4), RB(R_GPEF_INTR1_CLR, 4),
                    RB(R_GPEF_INTR1_RAW, 4), RB(R_GPEF_INTR1_STT, 4) },
        },
    },

    {
        .name = "E5",
        .o = RB(R_GPEFGH_O, 5), .oe = RB(R_GPEFGH_OE, 5),
        .i = RB(R_GPEFGH_I, 5), .ie = RB(R_GPEFGH_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPEFGH_PU, 5), .pd = RB(R_GPEFGH_PD, 5),
        .func = { RB(R_FUNC1_EFGH_EN, 5), RB(R_FUNC2_EFGH_EN, 5),
                  RB(NO_REG, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 5), RB(R_GPEF_INTR0_CLR, 5),
                    RB(R_GPEF_INTR0_RAW, 5), RB(R_GPEF_INTR0_STT, 5) },
            [1] = { RB(R_GPEF_INTR1_MSK, 5), RB(R_GPEF_INTR1_CLR, 5),
                    RB(R_GPEF_INTR1_RAW, 5), RB(R_GPEF_INTR1_STT, 5) },
        },
    },

    {
        .name = "E6",
        .o = RB(R_GPEFGH_O, 6), .oe = RB(R_GPEFGH_OE, 6),
        .i = RB(R_GPEFGH_I, 6), .ie = RB(R_GPEFGH_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPEFGH_PU, 6), .pd = RB(R_GPEFGH_PD, 6),
        .func = { RB(R_FUNC1_EFGH_EN, 6), RB(R_FUNC2_EFGH_EN, 6),
                  RB(NO_REG, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 6), RB(R_GPEF_INTR0_CLR, 6),
                    RB(R_GPEF_INTR0_RAW, 6), RB(R_GPEF_INTR0_STT, 6) },
            [1] = { RB(R_GPEF_INTR1_MSK, 6), RB(R_GPEF_INTR1_CLR, 6),
                    RB(R_GPEF_INTR1_RAW, 6), RB(R_GPEF_INTR1_STT, 6) },
        },
    },

    {
        .name = "E7",
        .o = RB(R_GPEFGH_O, 7), .oe = RB(R_GPEFGH_OE, 7),
        .i = RB(R_GPEFGH_I, 7), .ie = RB(R_GPEFGH_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPEFGH_PU, 7), .pd = RB(R_GPEFGH_PD, 7),
        .func = { RB(R_FUNC1_EFGH_EN, 7), RB(R_FUNC2_EFGH_EN, 7),
                  RB(NO_REG, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 7), RB(R_GPEF_INTR0_CLR, 7),
                    RB(R_GPEF_INTR0_RAW, 7), RB(R_GPEF_INTR0_STT, 7) },
            [1] = { RB(R_GPEF_INTR1_MSK, 7), RB(R_GPEF_INTR1_CLR, 7),
                    RB(R_GPEF_INTR1_RAW, 7), RB(R_GPEF_INTR1_STT, 7) },
        },
    },

    {
        .name = "F0",
        .o = RB(R_GPEFGH_O, 8), .oe = RB(R_GPEFGH_OE, 8),
        .i = RB(R_GPEFGH_I, 8), .ie = RB(R_GPEFGH_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPEFGH_PU, 8), .pd = RB(R_GPEFGH_PD, 8),
        .func = { RB(R_FUNC1_EFGH_EN, 8), RB(R_FUNC2_EFGH_EN, 8),
                  RB(NO_REG, 8), RB(NO_REG, 8),
                  RB(R_FUNC5_EFGH_EN, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 16), RB(R_GPEF_INTR0_CLR, 16),
                    RB(R_GPEF_INTR0_RAW, 16), RB(R_GPEF_INTR0_STT, 16) },
            [1] = { RB(R_GPEF_INTR1_MSK, 16), RB(R_GPEF_INTR1_CLR, 16),
                    RB(R_GPEF_INTR1_RAW, 16), RB(R_GPEF_INTR1_STT, 16) },
        },
    },

    {
        .name = "F1",
        .o = RB(R_GPEFGH_O, 9), .oe = RB(R_GPEFGH_OE, 9),
        .i = RB(R_GPEFGH_I, 9), .ie = RB(R_GPEFGH_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPEFGH_PU, 9), .pd = RB(R_GPEFGH_PD, 9),
        .func = { RB(R_FUNC1_EFGH_EN, 9), RB(R_FUNC2_EFGH_EN, 9),
                  RB(NO_REG, 9), RB(NO_REG, 9),
                  RB(R_FUNC5_EFGH_EN, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 17), RB(R_GPEF_INTR0_CLR, 17),
                    RB(R_GPEF_INTR0_RAW, 17), RB(R_GPEF_INTR0_STT, 17) },
            [1] = { RB(R_GPEF_INTR1_MSK, 17), RB(R_GPEF_INTR1_CLR, 17),
                    RB(R_GPEF_INTR1_RAW, 17), RB(R_GPEF_INTR1_STT, 17) },
        },
    },

    {
        .name = "F2",
        .o = RB(R_GPEFGH_O, 10), .oe = RB(R_GPEFGH_OE, 10),
        .i = RB(R_GPEFGH_I, 10), .ie = RB(R_GPEFGH_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPEFGH_PU, 10), .pd = RB(R_GPEFGH_PD, 10),
        .func = { RB(R_FUNC1_EFGH_EN, 10), RB(R_FUNC2_EFGH_EN, 10),
                  RB(NO_REG, 10), RB(NO_REG, 10),
                  RB(R_FUNC5_EFGH_EN, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 18), RB(R_GPEF_INTR0_CLR, 18),
                    RB(R_GPEF_INTR0_RAW, 18), RB(R_GPEF_INTR0_STT, 18) },
            [1] = { RB(R_GPEF_INTR1_MSK, 18), RB(R_GPEF_INTR1_CLR, 18),
                    RB(R_GPEF_INTR1_RAW, 18), RB(R_GPEF_INTR1_STT, 18) },
        },
    },

    {
        .name = "F3",
        .o = RB(R_GPEFGH_O, 11), .oe = RB(R_GPEFGH_OE, 11),
        .i = RB(R_GPEFGH_I, 11), .ie = RB(R_GPEFGH_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPEFGH_PU, 11), .pd = RB(R_GPEFGH_PD, 11),
        .func = { RB(R_FUNC1_EFGH_EN, 11), RB(R_FUNC2_EFGH_EN, 11),
                  RB(NO_REG, 11), RB(NO_REG, 11),
                  RB(R_FUNC5_EFGH_EN, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 19), RB(R_GPEF_INTR0_CLR, 19),
                    RB(R_GPEF_INTR0_RAW, 19), RB(R_GPEF_INTR0_STT, 19) },
            [1] = { RB(R_GPEF_INTR1_MSK, 19), RB(R_GPEF_INTR1_CLR, 19),
                    RB(R_GPEF_INTR1_RAW, 19), RB(R_GPEF_INTR1_STT, 19) },
        },
    },

    {
        .name = "F4",
        .o = RB(R_GPEFGH_O, 12), .oe = RB(R_GPEFGH_OE, 12),
        .i = RB(R_GPEFGH_I, 12), .ie = RB(R_GPEFGH_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPEFGH_PU, 12), .pd = RB(R_GPEFGH_PD, 12),
        .func = { RB(R_FUNC1_EFGH_EN, 12), RB(R_FUNC2_EFGH_EN, 12),
                  RB(NO_REG, 12), RB(NO_REG, 12),
                  RB(R_FUNC5_EFGH_EN, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 20), RB(R_GPEF_INTR0_CLR, 20),
                    RB(R_GPEF_INTR0_RAW, 20), RB(R_GPEF_INTR0_STT, 20) },
            [1] = { RB(R_GPEF_INTR1_MSK, 20), RB(R_GPEF_INTR1_CLR, 20),
                    RB(R_GPEF_INTR1_RAW, 20), RB(R_GPEF_INTR1_STT, 20) },
        },
    },

    {
        .name = "F5",
        .o = RB(R_GPEFGH_O, 13), .oe = RB(R_GPEFGH_OE, 13),
        .i = RB(R_GPEFGH_I, 13), .ie = RB(R_GPEFGH_IE, 13),
        .ode = RB(NO_REG, 13),
        .pu = RB(R_GPEFGH_PU, 13), .pd = RB(R_GPEFGH_PD, 13),
        .func = { RB(R_FUNC1_EFGH_EN, 13), RB(R_FUNC2_EFGH_EN, 13),
                  RB(NO_REG, 13), RB(NO_REG, 13),
                  RB(R_FUNC5_EFGH_EN, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 21), RB(R_GPEF_INTR0_CLR, 21),
                    RB(R_GPEF_INTR0_RAW, 21), RB(R_GPEF_INTR0_STT, 21) },
            [1] = { RB(R_GPEF_INTR1_MSK, 21), RB(R_GPEF_INTR1_CLR, 21),
                    RB(R_GPEF_INTR1_RAW, 21), RB(R_GPEF_INTR1_STT, 21) },
        },
    },

    {
        .name = "F6",
        .o = RB(R_GPEFGH_O, 14), .oe = RB(R_GPEFGH_OE, 14),
        .i = RB(R_GPEFGH_I, 14), .ie = RB(R_GPEFGH_IE, 14),
        .ode = RB(NO_REG, 14),
        .pu = RB(R_GPEFGH_PU, 14), .pd = RB(R_GPEFGH_PD, 14),
        .func = { RB(R_FUNC1_EFGH_EN, 14), RB(R_FUNC2_EFGH_EN, 14),
                  RB(NO_REG, 14), RB(NO_REG, 14),
                  RB(R_FUNC5_EFGH_EN, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 22), RB(R_GPEF_INTR0_CLR, 22),
                    RB(R_GPEF_INTR0_RAW, 22), RB(R_GPEF_INTR0_STT, 22) },
            [1] = { RB(R_GPEF_INTR1_MSK, 22), RB(R_GPEF_INTR1_CLR, 22),
                    RB(R_GPEF_INTR1_RAW, 22), RB(R_GPEF_INTR1_STT, 22) },
        },
    },

    {
        .name = "F7",
        .o = RB(R_GPEFGH_O, 15), .oe = RB(R_GPEFGH_OE, 15),
        .i = RB(R_GPEFGH_I, 15), .ie = RB(R_GPEFGH_IE, 15),
        .ode = RB(NO_REG, 15),
        .pu = RB(R_GPEFGH_PU, 15), .pd = RB(R_GPEFGH_PD, 15),
        .func = { RB(R_FUNC1_EFGH_EN, 15), RB(R_FUNC2_EFGH_EN, 15),
                  RB(NO_REG, 15), RB(NO_REG, 15),
                  RB(R_FUNC5_EFGH_EN, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEF_INTR0_MSK, 23), RB(R_GPEF_INTR0_CLR, 23),
                    RB(R_GPEF_INTR0_RAW, 23), RB(R_GPEF_INTR0_STT, 23) },
            [1] = { RB(R_GPEF_INTR1_MSK, 23), RB(R_GPEF_INTR1_CLR, 23),
                    RB(R_GPEF_INTR1_RAW, 23), RB(R_GPEF_INTR1_STT, 23) },
        },
    },

    {
        .name = "G0",
        .o = RB(R_GPEFGH_O, 16), .oe = RB(R_GPEFGH_OE, 16),
        .i = RB(R_GPEFGH_I, 16), .ie = RB(R_GPEFGH_IE, 16),
        .ode = RB(NO_REG, 16),
        .pu = RB(R_GPEFGH_PU, 16), .pd = RB(R_GPEFGH_PD, 16),
        .func = { RB(R_FUNC1_EFGH_EN, 16), RB(R_FUNC2_EFGH_EN, 16),
                  RB(R_FUNC3_EFGH_EN, 16), RB(R_FUNC4_EFGH_EN, 16),
                  RB(NO_REG, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 0), RB(R_GPGH_INTR0_CLR, 0),
                    RB(R_GPGH_INTR0_RAW, 0), RB(R_GPGH_INTR0_STT, 0) },
            [1] = { RB(R_GPGH_INTR1_MSK, 0), RB(R_GPGH_INTR1_CLR, 0),
                    RB(R_GPGH_INTR1_RAW, 0), RB(R_GPGH_INTR1_STT, 0) },
        },
    },

    {
        .name = "G1",
        .o = RB(R_GPEFGH_O, 17), .oe = RB(R_GPEFGH_OE, 17),
        .i = RB(R_GPEFGH_I, 17), .ie = RB(R_GPEFGH_IE, 17),
        .ode = RB(NO_REG, 17),
        .pu = RB(R_GPEFGH_PU, 17), .pd = RB(R_GPEFGH_PD, 17),
        .func = { RB(R_FUNC1_EFGH_EN, 17), RB(R_FUNC2_EFGH_EN, 17),
                  RB(R_FUNC3_EFGH_EN, 17), RB(R_FUNC4_EFGH_EN, 17),
                  RB(NO_REG, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 1), RB(R_GPGH_INTR0_CLR, 1),
                    RB(R_GPGH_INTR0_RAW, 1), RB(R_GPGH_INTR0_STT, 1) },
            [1] = { RB(R_GPGH_INTR1_MSK, 1), RB(R_GPGH_INTR1_CLR, 1),
                    RB(R_GPGH_INTR1_RAW, 1), RB(R_GPGH_INTR1_STT, 1) },
        },
    },

    {
        .name = "G2",
        .o = RB(R_GPEFGH_O, 18), .oe = RB(R_GPEFGH_OE, 18),
        .i = RB(R_GPEFGH_I, 18), .ie = RB(R_GPEFGH_IE, 18),
        .ode = RB(NO_REG, 18),
        .pu = RB(R_GPEFGH_PU, 18), .pd = RB(R_GPEFGH_PD, 18),
        .func = { RB(R_FUNC1_EFGH_EN, 18), RB(R_FUNC2_EFGH_EN, 18),
                  RB(R_FUNC3_EFGH_EN, 18), RB(R_FUNC4_EFGH_EN, 18),
                  RB(NO_REG, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 2), RB(R_GPGH_INTR0_CLR, 2),
                    RB(R_GPGH_INTR0_RAW, 2), RB(R_GPGH_INTR0_STT, 2) },
            [1] = { RB(R_GPGH_INTR1_MSK, 2), RB(R_GPGH_INTR1_CLR, 2),
                    RB(R_GPGH_INTR1_RAW, 2), RB(R_GPGH_INTR1_STT, 2) },
        },
    },

    {
        .name = "G3",
        .o = RB(R_GPEFGH_O, 19), .oe = RB(R_GPEFGH_OE, 19),
        .i = RB(R_GPEFGH_I, 19), .ie = RB(R_GPEFGH_IE, 19),
        .ode = RB(NO_REG, 19),
        .pu = RB(R_GPEFGH_PU, 19), .pd = RB(R_GPEFGH_PD, 19),
        .func = { RB(R_FUNC1_EFGH_EN, 19), RB(R_FUNC2_EFGH_EN, 19),
                  RB(R_FUNC3_EFGH_EN, 19), RB(R_FUNC4_EFGH_EN, 19),
                  RB(NO_REG, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 3), RB(R_GPGH_INTR0_CLR, 3),
                    RB(R_GPGH_INTR0_RAW, 3), RB(R_GPGH_INTR0_STT, 3) },
            [1] = { RB(R_GPGH_INTR1_MSK, 3), RB(R_GPGH_INTR1_CLR, 3),
                    RB(R_GPGH_INTR1_RAW, 3), RB(R_GPGH_INTR1_STT, 3) },
        },
    },

    {
        .name = "G4",
        .o = RB(R_GPEFGH_O, 20), .oe = RB(R_GPEFGH_OE, 20),
        .i = RB(R_GPEFGH_I, 20), .ie = RB(R_GPEFGH_IE, 20),
        .ode = RB(NO_REG, 20),
        .pu = RB(R_GPEFGH_PU, 20), .pd = RB(R_GPEFGH_PD, 20),
        .func = { RB(R_FUNC1_EFGH_EN, 20), RB(R_FUNC2_EFGH_EN, 20),
                  RB(R_FUNC3_EFGH_EN, 20), RB(R_FUNC4_EFGH_EN, 20),
                  RB(NO_REG, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 4), RB(R_GPGH_INTR0_CLR, 4),
                    RB(R_GPGH_INTR0_RAW, 4), RB(R_GPGH_INTR0_STT, 4) },
            [1] = { RB(R_GPGH_INTR1_MSK, 4), RB(R_GPGH_INTR1_CLR, 4),
                    RB(R_GPGH_INTR1_RAW, 4), RB(R_GPGH_INTR1_STT, 4) },
        },
    },

    {
        .name = "G5",
        .o = RB(R_GPEFGH_O, 21), .oe = RB(R_GPEFGH_OE, 21),
        .i = RB(R_GPEFGH_I, 21), .ie = RB(R_GPEFGH_IE, 21),
        .ode = RB(NO_REG, 21),
        .pu = RB(R_GPEFGH_PU, 21), .pd = RB(R_GPEFGH_PD, 21),
        .func = { RB(R_FUNC1_EFGH_EN, 21), RB(R_FUNC2_EFGH_EN, 21),
                  RB(R_FUNC3_EFGH_EN, 21), RB(R_FUNC4_EFGH_EN, 21),
                  RB(NO_REG, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 5), RB(R_GPGH_INTR0_CLR, 5),
                    RB(R_GPGH_INTR0_RAW, 5), RB(R_GPGH_INTR0_STT, 5) },
            [1] = { RB(R_GPGH_INTR1_MSK, 5), RB(R_GPGH_INTR1_CLR, 5),
                    RB(R_GPGH_INTR1_RAW, 5), RB(R_GPGH_INTR1_STT, 5) },
        },
    },

    {
        .name = "G6",
        .o = RB(R_GPEFGH_O, 22), .oe = RB(R_GPEFGH_OE, 22),
        .i = RB(R_GPEFGH_I, 22), .ie = RB(R_GPEFGH_IE, 22),
        .ode = RB(NO_REG, 22),
        .pu = RB(R_GPEFGH_PU, 22), .pd = RB(R_GPEFGH_PD, 22),
        .func = { RB(R_FUNC1_EFGH_EN, 22), RB(R_FUNC2_EFGH_EN, 22),
                  RB(R_FUNC3_EFGH_EN, 22), RB(R_FUNC4_EFGH_EN, 22),
                  RB(NO_REG, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 6), RB(R_GPGH_INTR0_CLR, 6),
                    RB(R_GPGH_INTR0_RAW, 6), RB(R_GPGH_INTR0_STT, 6) },
            [1] = { RB(R_GPGH_INTR1_MSK, 6), RB(R_GPGH_INTR1_CLR, 6),
                    RB(R_GPGH_INTR1_RAW, 6), RB(R_GPGH_INTR1_STT, 6) },
        },
    },

    {
        .name = "G7",
        .o = RB(R_GPEFGH_O, 23), .oe = RB(R_GPEFGH_OE, 23),
        .i = RB(R_GPEFGH_I, 23), .ie = RB(R_GPEFGH_IE, 23),
        .ode = RB(NO_REG, 23),
        .pu = RB(R_GPEFGH_PU, 23), .pd = RB(R_GPEFGH_PD, 23),
        .func = { RB(R_FUNC1_EFGH_EN, 23), RB(R_FUNC2_EFGH_EN, 23),
                  RB(R_FUNC3_EFGH_EN, 23), RB(R_FUNC4_EFGH_EN, 23),
                  RB(NO_REG, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 7), RB(R_GPGH_INTR0_CLR, 7),
                    RB(R_GPGH_INTR0_RAW, 7), RB(R_GPGH_INTR0_STT, 7) },
            [1] = { RB(R_GPGH_INTR1_MSK, 7), RB(R_GPGH_INTR1_CLR, 7),
                    RB(R_GPGH_INTR1_RAW, 7), RB(R_GPGH_INTR1_STT, 7) },
        },
    },

    {
        .name = "H0",
        .o = RB(R_GPEFGH_O, 24), .oe = RB(R_GPEFGH_OE, 24),
        .i = RB(R_GPEFGH_I, 24), .ie = RB(R_GPEFGH_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPEFGH_PU, 24), .pd = RB(R_GPEFGH_PD, 24),
        .func = { RB(R_FUNC1_EFGH_EN, 24), RB(R_FUNC2_EFGH_EN, 24),
                  RB(R_FUNC3_EFGH_EN, 24), RB(R_FUNC4_EFGH_EN, 24),
                  RB(R_FUNC5_EFGH_EN, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 16), RB(R_GPGH_INTR0_CLR, 16),
                    RB(R_GPGH_INTR0_RAW, 16), RB(R_GPGH_INTR0_STT, 16) },
            [1] = { RB(R_GPGH_INTR1_MSK, 16), RB(R_GPGH_INTR1_CLR, 16),
                    RB(R_GPGH_INTR1_RAW, 16), RB(R_GPGH_INTR1_STT, 16) },
        },
    },

    {
        .name = "H1",
        .o = RB(R_GPEFGH_O, 25), .oe = RB(R_GPEFGH_OE, 25),
        .i = RB(R_GPEFGH_I, 25), .ie = RB(R_GPEFGH_IE, 25),
        .ode = RB(NO_REG, 25),
        .pu = RB(R_GPEFGH_PU, 25), .pd = RB(R_GPEFGH_PD, 25),
        .func = { RB(R_FUNC1_EFGH_EN, 25), RB(R_FUNC2_EFGH_EN, 25),
                  RB(R_FUNC3_EFGH_EN, 25), RB(R_FUNC4_EFGH_EN, 25),
                  RB(R_FUNC5_EFGH_EN, 25) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 17), RB(R_GPGH_INTR0_CLR, 17),
                    RB(R_GPGH_INTR0_RAW, 17), RB(R_GPGH_INTR0_STT, 17) },
            [1] = { RB(R_GPGH_INTR1_MSK, 17), RB(R_GPGH_INTR1_CLR, 17),
                    RB(R_GPGH_INTR1_RAW, 17), RB(R_GPGH_INTR1_STT, 17) },
        },
    },

    {
        .name = "H2",
        .o = RB(R_GPEFGH_O, 26), .oe = RB(R_GPEFGH_OE, 26),
        .i = RB(R_GPEFGH_I, 26), .ie = RB(R_GPEFGH_IE, 26),
        .ode = RB(NO_REG, 26),
        .pu = RB(R_GPEFGH_PU, 26), .pd = RB(R_GPEFGH_PD, 26),
        .func = { RB(R_FUNC1_EFGH_EN, 26), RB(R_FUNC2_EFGH_EN, 26),
                  RB(R_FUNC3_EFGH_EN, 26), RB(R_FUNC4_EFGH_EN, 26),
                  RB(R_FUNC5_EFGH_EN, 26) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 18), RB(R_GPGH_INTR0_CLR, 18),
                    RB(R_GPGH_INTR0_RAW, 18), RB(R_GPGH_INTR0_STT, 18) },
            [1] = { RB(R_GPGH_INTR1_MSK, 18), RB(R_GPGH_INTR1_CLR, 18),
                    RB(R_GPGH_INTR1_RAW, 18), RB(R_GPGH_INTR1_STT, 18) },
        },
    },

    {
        .name = "H3",
        .o = RB(R_GPEFGH_O, 27), .oe = RB(R_GPEFGH_OE, 27),
        .i = RB(R_GPEFGH_I, 27), .ie = RB(R_GPEFGH_IE, 27),
        .ode = RB(NO_REG, 27),
        .pu = RB(R_GPEFGH_PU, 27), .pd = RB(R_GPEFGH_PD, 27),
        .func = { RB(R_FUNC1_EFGH_EN, 27), RB(R_FUNC2_EFGH_EN, 27),
                  RB(R_FUNC3_EFGH_EN, 27), RB(R_FUNC4_EFGH_EN, 27),
                  RB(R_FUNC5_EFGH_EN, 27) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPGH_INTR0_MSK, 19), RB(R_GPGH_INTR0_CLR, 19),
                    RB(R_GPGH_INTR0_RAW, 19), RB(R_GPGH_INTR0_STT, 19) },
            [1] = { RB(R_GPGH_INTR1_MSK, 19), RB(R_GPGH_INTR1_CLR, 19),
                    RB(R_GPGH_INTR1_RAW, 19), RB(R_GPGH_INTR1_STT, 19) },
        },
    },

    {
        .name = "I0",
        .o = RB(R_GPIJKL_O, 0), .oe = RB(R_GPIJKL_OE, 0),
        .i = RB(R_GPIJKL_I, 0), .ie = RB(R_GPIJKL_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPIL_PU, 0), .pd = RB(R_GPIJKL_PD, 0),
        .func = { RB(R_FUNC1_IJKL_EN, 0), RB(R_FUNC2_IJKL_EN, 0),
                  RB(R_FUNC3_IJKL_EN, 0), RB(NO_REG, 0),
                  RB(NO_REG, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 0), RB(R_GPIJ_INTR0_CLR, 0),
                    RB(R_GPIJ_INTR0_RAW, 0), RB(R_GPIJ_INTR0_STT, 0) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 0), RB(R_GPIJ_INTR1_CLR, 0),
                    RB(R_GPIJ_INTR1_RAW, 0), RB(R_GPIJ_INTR1_STT, 0) },
        },
    },

    {
        .name = "I1",
        .o = RB(R_GPIJKL_O, 1), .oe = RB(R_GPIJKL_OE, 1),
        .i = RB(R_GPIJKL_I, 1), .ie = RB(R_GPIJKL_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPIL_PU, 1), .pd = RB(R_GPIJKL_PD, 1),
        .func = { RB(R_FUNC1_IJKL_EN, 1), RB(R_FUNC2_IJKL_EN, 1),
                  RB(R_FUNC3_IJKL_EN, 1), RB(NO_REG, 1),
                  RB(NO_REG, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 1), RB(R_GPIJ_INTR0_CLR, 1),
                    RB(R_GPIJ_INTR0_RAW, 1), RB(R_GPIJ_INTR0_STT, 1) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 1), RB(R_GPIJ_INTR1_CLR, 1),
                    RB(R_GPIJ_INTR1_RAW, 1), RB(R_GPIJ_INTR1_STT, 1) },
        },
    },

    {
        .name = "I2",
        .o = RB(R_GPIJKL_O, 2), .oe = RB(R_GPIJKL_OE, 2),
        .i = RB(R_GPIJKL_I, 2), .ie = RB(R_GPIJKL_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPIL_PU, 2), .pd = RB(R_GPIJKL_PD, 2),
        .func = { RB(R_FUNC1_IJKL_EN, 2), RB(R_FUNC2_IJKL_EN, 2),
                  RB(R_FUNC3_IJKL_EN, 2), RB(NO_REG, 2),
                  RB(NO_REG, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 2), RB(R_GPIJ_INTR0_CLR, 2),
                    RB(R_GPIJ_INTR0_RAW, 2), RB(R_GPIJ_INTR0_STT, 2) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 2), RB(R_GPIJ_INTR1_CLR, 2),
                    RB(R_GPIJ_INTR1_RAW, 2), RB(R_GPIJ_INTR1_STT, 2) },
        },
    },

    {
        .name = "I3",
        .o = RB(R_GPIJKL_O, 3), .oe = RB(R_GPIJKL_OE, 3),
        .i = RB(R_GPIJKL_I, 3), .ie = RB(R_GPIJKL_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPIL_PU, 3), .pd = RB(R_GPIJKL_PD, 3),
        .func = { RB(R_FUNC1_IJKL_EN, 3), RB(R_FUNC2_IJKL_EN, 3),
                  RB(R_FUNC3_IJKL_EN, 3), RB(NO_REG, 3),
                  RB(NO_REG, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 3), RB(R_GPIJ_INTR0_CLR, 3),
                    RB(R_GPIJ_INTR0_RAW, 3), RB(R_GPIJ_INTR0_STT, 3) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 3), RB(R_GPIJ_INTR1_CLR, 3),
                    RB(R_GPIJ_INTR1_RAW, 3), RB(R_GPIJ_INTR1_STT, 3) },
        },
    },

    {
        .name = "I4",
        .o = RB(R_GPIJKL_O, 4), .oe = RB(R_GPIJKL_OE, 4),
        .i = RB(R_GPIJKL_I, 4), .ie = RB(R_GPIJKL_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPIL_PU, 4), .pd = RB(R_GPIJKL_PD, 4),
        .func = { RB(R_FUNC1_IJKL_EN, 4), RB(R_FUNC2_IJKL_EN, 4),
                  RB(R_FUNC3_IJKL_EN, 4), RB(NO_REG, 4),
                  RB(NO_REG, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 4), RB(R_GPIJ_INTR0_CLR, 4),
                    RB(R_GPIJ_INTR0_RAW, 4), RB(R_GPIJ_INTR0_STT, 4) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 4), RB(R_GPIJ_INTR1_CLR, 4),
                    RB(R_GPIJ_INTR1_RAW, 4), RB(R_GPIJ_INTR1_STT, 4) },
        },
    },

    {
        .name = "I5",
        .o = RB(R_GPIJKL_O, 5), .oe = RB(R_GPIJKL_OE, 5),
        .i = RB(R_GPIJKL_I, 5), .ie = RB(R_GPIJKL_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPIL_PU, 5), .pd = RB(R_GPIJKL_PD, 5),
        .func = { RB(R_FUNC1_IJKL_EN, 5), RB(R_FUNC2_IJKL_EN, 5),
                  RB(R_FUNC3_IJKL_EN, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 5), RB(R_GPIJ_INTR0_CLR, 5),
                    RB(R_GPIJ_INTR0_RAW, 5), RB(R_GPIJ_INTR0_STT, 5) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 5), RB(R_GPIJ_INTR1_CLR, 5),
                    RB(R_GPIJ_INTR1_RAW, 5), RB(R_GPIJ_INTR1_STT, 5) },
        },
    },

    {
        .name = "I6",
        .o = RB(R_GPIJKL_O, 6), .oe = RB(R_GPIJKL_OE, 6),
        .i = RB(R_GPIJKL_I, 6), .ie = RB(R_GPIJKL_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPIL_PU, 6), .pd = RB(R_GPIJKL_PD, 6),
        .func = { RB(R_FUNC1_IJKL_EN, 6), RB(R_FUNC2_IJKL_EN, 6),
                  RB(R_FUNC3_IJKL_EN, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 6), RB(R_GPIJ_INTR0_CLR, 6),
                    RB(R_GPIJ_INTR0_RAW, 6), RB(R_GPIJ_INTR0_STT, 6) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 6), RB(R_GPIJ_INTR1_CLR, 6),
                    RB(R_GPIJ_INTR1_RAW, 6), RB(R_GPIJ_INTR1_STT, 6) },
        },
    },

    {
        .name = "I7",
        .o = RB(R_GPIJKL_O, 7), .oe = RB(R_GPIJKL_OE, 7),
        .i = RB(R_GPIJKL_I, 7), .ie = RB(R_GPIJKL_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPIL_PU, 7), .pd = RB(R_GPIJKL_PD, 7),
        .func = { RB(R_FUNC1_IJKL_EN, 7), RB(R_FUNC2_IJKL_EN, 7),
                  RB(R_FUNC3_IJKL_EN, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 7), RB(R_GPIJ_INTR0_CLR, 7),
                    RB(R_GPIJ_INTR0_RAW, 7), RB(R_GPIJ_INTR0_STT, 7) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 7), RB(R_GPIJ_INTR1_CLR, 7),
                    RB(R_GPIJ_INTR1_RAW, 7), RB(R_GPIJ_INTR1_STT, 7) },
        },
    },

    {
        .name = "J0",
        .o = RB(R_GPIJKL_O, 8), .oe = RB(R_GPIJKL_OE, 8),
        .i = RB(R_GPIJKL_I, 8), .ie = RB(R_GPIJKL_IE, 8),
        .ode = RB(R_GPIJKL_ODE, 8),
        .pu = RB(R_GPJ_PU, 0), .pd = RB(R_GPIJKL_PD, 8),
        .func = { RB(R_FUNC1_IJKL_EN, 8), RB(R_FUNC2_IJKL_EN, 8),
                  RB(R_FUNC3_IJKL_EN, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 16), RB(R_GPIJ_INTR0_CLR, 16),
                    RB(R_GPIJ_INTR0_RAW, 16), RB(R_GPIJ_INTR0_STT, 16) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 16), RB(R_GPIJ_INTR1_CLR, 16),
                    RB(R_GPIJ_INTR1_RAW, 16), RB(R_GPIJ_INTR1_STT, 16) },
        },
    },

    {
        .name = "J1",
        .o = RB(R_GPIJKL_O, 9), .oe = RB(R_GPIJKL_OE, 9),
        .i = RB(R_GPIJKL_I, 9), .ie = RB(R_GPIJKL_IE, 9),
        .ode = RB(R_GPIJKL_ODE, 9),
        .pu = RB(R_GPJ_PU, 1), .pd = RB(R_GPIJKL_PD, 9),
        .func = { RB(R_FUNC1_IJKL_EN, 9), RB(R_FUNC2_IJKL_EN, 9),
                  RB(R_FUNC3_IJKL_EN, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 17), RB(R_GPIJ_INTR0_CLR, 17),
                    RB(R_GPIJ_INTR0_RAW, 17), RB(R_GPIJ_INTR0_STT, 17) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 17), RB(R_GPIJ_INTR1_CLR, 17),
                    RB(R_GPIJ_INTR1_RAW, 17), RB(R_GPIJ_INTR1_STT, 17) },
        },
    },

    {
        .name = "J2",
        .o = RB(R_GPIJKL_O, 10), .oe = RB(R_GPIJKL_OE, 10),
        .i = RB(R_GPIJKL_I, 10), .ie = RB(R_GPIJKL_IE, 10),
        .ode = RB(R_GPIJKL_ODE, 10),
        .pu = RB(R_GPJ_PU, 2), .pd = RB(R_GPIJKL_PD, 10),
        .func = { RB(R_FUNC1_IJKL_EN, 10), RB(R_FUNC2_IJKL_EN, 10),
                  RB(R_FUNC3_IJKL_EN, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 18), RB(R_GPIJ_INTR0_CLR, 18),
                    RB(R_GPIJ_INTR0_RAW, 18), RB(R_GPIJ_INTR0_STT, 18) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 18), RB(R_GPIJ_INTR1_CLR, 18),
                    RB(R_GPIJ_INTR1_RAW, 18), RB(R_GPIJ_INTR1_STT, 18) },
        },
    },

    {
        .name = "J3",
        .o = RB(R_GPIJKL_O, 11), .oe = RB(R_GPIJKL_OE, 11),
        .i = RB(R_GPIJKL_I, 11), .ie = RB(R_GPIJKL_IE, 11),
        .ode = RB(R_GPIJKL_ODE, 11),
        .pu = RB(R_GPJ_PU, 3), .pd = RB(R_GPIJKL_PD, 11),
        .func = { RB(R_FUNC1_IJKL_EN, 11), RB(R_FUNC2_IJKL_EN, 11),
                  RB(R_FUNC3_IJKL_EN, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 19), RB(R_GPIJ_INTR0_CLR, 19),
                    RB(R_GPIJ_INTR0_RAW, 19), RB(R_GPIJ_INTR0_STT, 19) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 19), RB(R_GPIJ_INTR1_CLR, 19),
                    RB(R_GPIJ_INTR1_RAW, 19), RB(R_GPIJ_INTR1_STT, 19) },
        },
    },

    {
        .name = "J4",
        .o = RB(R_GPIJKL_O, 12), .oe = RB(R_GPIJKL_OE, 12),
        .i = RB(R_GPIJKL_I, 12), .ie = RB(R_GPIJKL_IE, 12),
        .ode = RB(R_GPIJKL_ODE, 12),
        .pu = RB(R_GPJ_PU, 4), .pd = RB(R_GPIJKL_PD, 12),
        .func = { RB(R_FUNC1_IJKL_EN, 12), RB(R_FUNC2_IJKL_EN, 12),
                  RB(R_FUNC3_IJKL_EN, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 20), RB(R_GPIJ_INTR0_CLR, 20),
                    RB(R_GPIJ_INTR0_RAW, 20), RB(R_GPIJ_INTR0_STT, 20) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 20), RB(R_GPIJ_INTR1_CLR, 20),
                    RB(R_GPIJ_INTR1_RAW, 20), RB(R_GPIJ_INTR1_STT, 20) },
        },
    },

    {
        .name = "J5",
        .o = RB(R_GPIJKL_O, 13), .oe = RB(R_GPIJKL_OE, 13),
        .i = RB(R_GPIJKL_I, 13), .ie = RB(R_GPIJKL_IE, 13),
        .ode = RB(R_GPIJKL_ODE, 13),
        .pu = RB(R_GPJ_PU, 5), .pd = RB(R_GPIJKL_PD, 13),
        .func = { RB(R_FUNC1_IJKL_EN, 13), RB(R_FUNC2_IJKL_EN, 13),
                  RB(R_FUNC3_IJKL_EN, 13), RB(NO_REG, 13),
                  RB(NO_REG, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 21), RB(R_GPIJ_INTR0_CLR, 21),
                    RB(R_GPIJ_INTR0_RAW, 21), RB(R_GPIJ_INTR0_STT, 21) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 21), RB(R_GPIJ_INTR1_CLR, 21),
                    RB(R_GPIJ_INTR1_RAW, 21), RB(R_GPIJ_INTR1_STT, 21) },
        },
    },

    {
        .name = "J6",
        .o = RB(R_GPIJKL_O, 14), .oe = RB(R_GPIJKL_OE, 14),
        .i = RB(R_GPIJKL_I, 14), .ie = RB(R_GPIJKL_IE, 14),
        .ode = RB(R_GPIJKL_ODE, 14),
        .pu = RB(R_GPJ_PU, 6), .pd = RB(R_GPIJKL_PD, 14),
        .func = { RB(R_FUNC1_IJKL_EN, 14), RB(R_FUNC2_IJKL_EN, 14),
                  RB(R_FUNC3_IJKL_EN, 14), RB(NO_REG, 14),
                  RB(NO_REG, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 22), RB(R_GPIJ_INTR0_CLR, 22),
                    RB(R_GPIJ_INTR0_RAW, 22), RB(R_GPIJ_INTR0_STT, 22) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 22), RB(R_GPIJ_INTR1_CLR, 22),
                    RB(R_GPIJ_INTR1_RAW, 22), RB(R_GPIJ_INTR1_STT, 22) },
        },
    },

    {
        .name = "J7",
        .o = RB(R_GPIJKL_O, 15), .oe = RB(R_GPIJKL_OE, 15),
        .i = RB(R_GPIJKL_I, 15), .ie = RB(R_GPIJKL_IE, 15),
        .ode = RB(R_GPIJKL_ODE, 15),
        .pu = RB(R_GPJ_PU, 7), .pd = RB(R_GPIJKL_PD, 15),
        .func = { RB(R_FUNC1_IJKL_EN, 15), RB(R_FUNC2_IJKL_EN, 15),
                  RB(R_FUNC3_IJKL_EN, 15), RB(NO_REG, 15),
                  RB(NO_REG, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPIJ_INTR0_MSK, 23), RB(R_GPIJ_INTR0_CLR, 23),
                    RB(R_GPIJ_INTR0_RAW, 23), RB(R_GPIJ_INTR0_STT, 23) },
            [1] = { RB(R_GPIJ_INTR1_MSK, 23), RB(R_GPIJ_INTR1_CLR, 23),
                    RB(R_GPIJ_INTR1_RAW, 23), RB(R_GPIJ_INTR1_STT, 23) },
        },
    },

    {
        .name = "K0",
        .o = RB(R_GPIJKL_O, 16), .oe = RB(R_GPIJKL_OE, 16),
        .i = RB(R_GPIJKL_I, 16), .ie = RB(R_GPIJKL_IE, 16),
        .ode = RB(R_GPIJKL_ODE, 16),
        .pu = RB(R_GPK_PU, 0), .pd = RB(R_GPIJKL_PD, 16),
        .func = { RB(R_FUNC1_IJKL_EN, 16), RB(R_FUNC2_IJKL_EN, 16),
                  RB(NO_REG, 16), RB(NO_REG, 16),
                  RB(NO_REG, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 0), RB(R_GPKL_INTR0_CLR, 0),
                    RB(R_GPKL_INTR0_RAW, 0), RB(R_GPKL_INTR0_STT, 0) },
            [1] = { RB(R_GPKL_INTR1_MSK, 0), RB(R_GPKL_INTR1_CLR, 0),
                    RB(R_GPKL_INTR1_RAW, 0), RB(R_GPKL_INTR1_STT, 0) },
        },
    },

    {
        .name = "K1",
        .o = RB(R_GPIJKL_O, 17), .oe = RB(R_GPIJKL_OE, 17),
        .i = RB(R_GPIJKL_I, 17), .ie = RB(R_GPIJKL_IE, 17),
        .ode = RB(R_GPIJKL_ODE, 17),
        .pu = RB(R_GPK_PU, 1), .pd = RB(R_GPIJKL_PD, 17),
        .func = { RB(R_FUNC1_IJKL_EN, 17), RB(R_FUNC2_IJKL_EN, 17),
                  RB(NO_REG, 17), RB(NO_REG, 17),
                  RB(NO_REG, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 1), RB(R_GPKL_INTR0_CLR, 1),
                    RB(R_GPKL_INTR0_RAW, 1), RB(R_GPKL_INTR0_STT, 1) },
            [1] = { RB(R_GPKL_INTR1_MSK, 1), RB(R_GPKL_INTR1_CLR, 1),
                    RB(R_GPKL_INTR1_RAW, 1), RB(R_GPKL_INTR1_STT, 1) },
        },
    },

    {
        .name = "K2",
        .o = RB(R_GPIJKL_O, 18), .oe = RB(R_GPIJKL_OE, 18),
        .i = RB(R_GPIJKL_I, 18), .ie = RB(R_GPIJKL_IE, 18),
        .ode = RB(R_GPIJKL_ODE, 18),
        .pu = RB(R_GPK_PU, 2), .pd = RB(R_GPIJKL_PD, 18),
        .func = { RB(R_FUNC1_IJKL_EN, 18), RB(R_FUNC2_IJKL_EN, 18),
                  RB(NO_REG, 18), RB(NO_REG, 18),
                  RB(NO_REG, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 2), RB(R_GPKL_INTR0_CLR, 2),
                    RB(R_GPKL_INTR0_RAW, 2), RB(R_GPKL_INTR0_STT, 2) },
            [1] = { RB(R_GPKL_INTR1_MSK, 2), RB(R_GPKL_INTR1_CLR, 2),
                    RB(R_GPKL_INTR1_RAW, 2), RB(R_GPKL_INTR1_STT, 2) },
        },
    },

    {
        .name = "K3",
        .o = RB(R_GPIJKL_O, 19), .oe = RB(R_GPIJKL_OE, 19),
        .i = RB(R_GPIJKL_I, 19), .ie = RB(R_GPIJKL_IE, 19),
        .ode = RB(R_GPIJKL_ODE, 19),
        .pu = RB(R_GPK_PU, 3), .pd = RB(R_GPIJKL_PD, 19),
        .func = { RB(R_FUNC1_IJKL_EN, 19), RB(R_FUNC2_IJKL_EN, 19),
                  RB(NO_REG, 19), RB(NO_REG, 19),
                  RB(NO_REG, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 3), RB(R_GPKL_INTR0_CLR, 3),
                    RB(R_GPKL_INTR0_RAW, 3), RB(R_GPKL_INTR0_STT, 3) },
            [1] = { RB(R_GPKL_INTR1_MSK, 3), RB(R_GPKL_INTR1_CLR, 3),
                    RB(R_GPKL_INTR1_RAW, 3), RB(R_GPKL_INTR1_STT, 3) },
        },
    },

    {
        .name = "K4",
        .o = RB(R_GPIJKL_O, 20), .oe = RB(R_GPIJKL_OE, 20),
        .i = RB(R_GPIJKL_I, 20), .ie = RB(R_GPIJKL_IE, 20),
        .ode = RB(R_GPIJKL_ODE, 20),
        .pu = RB(R_GPK_PU, 4), .pd = RB(R_GPIJKL_PD, 20),
        .func = { RB(R_FUNC1_IJKL_EN, 20), RB(R_FUNC2_IJKL_EN, 20),
                  RB(NO_REG, 20), RB(NO_REG, 20),
                  RB(NO_REG, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 4), RB(R_GPKL_INTR0_CLR, 4),
                    RB(R_GPKL_INTR0_RAW, 4), RB(R_GPKL_INTR0_STT, 4) },
            [1] = { RB(R_GPKL_INTR1_MSK, 4), RB(R_GPKL_INTR1_CLR, 4),
                    RB(R_GPKL_INTR1_RAW, 4), RB(R_GPKL_INTR1_STT, 4) },
        },
    },

    {
        .name = "K5",
        .o = RB(R_GPIJKL_O, 21), .oe = RB(R_GPIJKL_OE, 21),
        .i = RB(R_GPIJKL_I, 21), .ie = RB(R_GPIJKL_IE, 21),
        .ode = RB(R_GPIJKL_ODE, 21),
        .pu = RB(R_GPK_PU, 5), .pd = RB(R_GPIJKL_PD, 21),
        .func = { RB(R_FUNC1_IJKL_EN, 21), RB(R_FUNC2_IJKL_EN, 21),
                  RB(NO_REG, 21), RB(NO_REG, 21),
                  RB(NO_REG, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 5), RB(R_GPKL_INTR0_CLR, 5),
                    RB(R_GPKL_INTR0_RAW, 5), RB(R_GPKL_INTR0_STT, 5) },
            [1] = { RB(R_GPKL_INTR1_MSK, 5), RB(R_GPKL_INTR1_CLR, 5),
                    RB(R_GPKL_INTR1_RAW, 5), RB(R_GPKL_INTR1_STT, 5) },
        },
    },

    {
        .name = "K6",
        .o = RB(R_GPIJKL_O, 22), .oe = RB(R_GPIJKL_OE, 22),
        .i = RB(R_GPIJKL_I, 22), .ie = RB(R_GPIJKL_IE, 22),
        .ode = RB(R_GPIJKL_ODE, 22),
        .pu = RB(R_GPK_PU, 6), .pd = RB(R_GPIJKL_PD, 22),
        .func = { RB(R_FUNC1_IJKL_EN, 22), RB(R_FUNC2_IJKL_EN, 22),
                  RB(NO_REG, 22), RB(NO_REG, 22),
                  RB(NO_REG, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 6), RB(R_GPKL_INTR0_CLR, 6),
                    RB(R_GPKL_INTR0_RAW, 6), RB(R_GPKL_INTR0_STT, 6) },
            [1] = { RB(R_GPKL_INTR1_MSK, 6), RB(R_GPKL_INTR1_CLR, 6),
                    RB(R_GPKL_INTR1_RAW, 6), RB(R_GPKL_INTR1_STT, 6) },
        },
    },

    {
        .name = "K7",
        .o = RB(R_GPIJKL_O, 23), .oe = RB(R_GPIJKL_OE, 23),
        .i = RB(R_GPIJKL_I, 23), .ie = RB(R_GPIJKL_IE, 23),
        .ode = RB(R_GPIJKL_ODE, 23),
        .pu = RB(R_GPK_PU, 7), .pd = RB(R_GPIJKL_PD, 23),
        .func = { RB(R_FUNC1_IJKL_EN, 23), RB(R_FUNC2_IJKL_EN, 23),
                  RB(NO_REG, 23), RB(NO_REG, 23),
                  RB(NO_REG, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 7), RB(R_GPKL_INTR0_CLR, 7),
                    RB(R_GPKL_INTR0_RAW, 7), RB(R_GPKL_INTR0_STT, 7) },
            [1] = { RB(R_GPKL_INTR1_MSK, 7), RB(R_GPKL_INTR1_CLR, 7),
                    RB(R_GPKL_INTR1_RAW, 7), RB(R_GPKL_INTR1_STT, 7) },
        },
    },

    {
        .name = "L0",
        .o = RB(R_GPIJKL_O, 24), .oe = RB(R_GPIJKL_OE, 24),
        .i = RB(R_GPIJKL_I, 24), .ie = RB(R_GPIJKL_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPIL_PU, 8), .pd = RB(R_GPIJKL_PD, 24),
        .func = { RB(R_FUNC1_IJKL_EN, 24), RB(R_FUNC2_IJKL_EN, 24),
                  RB(NO_REG, 24), RB(NO_REG, 24),
                  RB(NO_REG, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 16), RB(R_GPKL_INTR0_CLR, 16),
                    RB(R_GPKL_INTR0_RAW, 16), RB(R_GPKL_INTR0_STT, 16) },
            [1] = { RB(R_GPKL_INTR1_MSK, 16), RB(R_GPKL_INTR1_CLR, 16),
                    RB(R_GPKL_INTR1_RAW, 16), RB(R_GPKL_INTR1_STT, 16) },
        },
    },

    {
        .name = "L1",
        .o = RB(R_GPIJKL_O, 25), .oe = RB(R_GPIJKL_OE, 25),
        .i = RB(R_GPIJKL_I, 25), .ie = RB(R_GPIJKL_IE, 25),
        .ode = RB(NO_REG, 25),
        .pu = RB(R_GPIL_PU, 9), .pd = RB(R_GPIJKL_PD, 25),
        .func = { RB(R_FUNC1_IJKL_EN, 25), RB(R_FUNC2_IJKL_EN, 25),
                  RB(NO_REG, 25), RB(NO_REG, 25),
                  RB(NO_REG, 25) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 17), RB(R_GPKL_INTR0_CLR, 17),
                    RB(R_GPKL_INTR0_RAW, 17), RB(R_GPKL_INTR0_STT, 17) },
            [1] = { RB(R_GPKL_INTR1_MSK, 17), RB(R_GPKL_INTR1_CLR, 17),
                    RB(R_GPKL_INTR1_RAW, 17), RB(R_GPKL_INTR1_STT, 17) },
        },
    },

    {
        .name = "L2",
        .o = RB(R_GPIJKL_O, 26), .oe = RB(R_GPIJKL_OE, 26),
        .i = RB(R_GPIJKL_I, 26), .ie = RB(R_GPIJKL_IE, 26),
        .ode = RB(NO_REG, 26),
        .pu = RB(R_GPIL_PU, 10), .pd = RB(R_GPIJKL_PD, 26),
        .func = { RB(R_FUNC1_IJKL_EN, 26), RB(R_FUNC2_IJKL_EN, 26),
                  RB(NO_REG, 26), RB(NO_REG, 26),
                  RB(NO_REG, 26) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 18), RB(R_GPKL_INTR0_CLR, 18),
                    RB(R_GPKL_INTR0_RAW, 18), RB(R_GPKL_INTR0_STT, 18) },
            [1] = { RB(R_GPKL_INTR1_MSK, 18), RB(R_GPKL_INTR1_CLR, 18),
                    RB(R_GPKL_INTR1_RAW, 18), RB(R_GPKL_INTR1_STT, 18) },
        },
    },

    {
        .name = "L3",
        .o = RB(R_GPIJKL_O, 27), .oe = RB(R_GPIJKL_OE, 27),
        .i = RB(R_GPIJKL_I, 27), .ie = RB(R_GPIJKL_IE, 27),
        .ode = RB(NO_REG, 27),
        .pu = RB(R_GPIL_PU, 11), .pd = RB(R_GPIJKL_PD, 27),
        .func = { RB(R_FUNC1_IJKL_EN, 27), RB(R_FUNC2_IJKL_EN, 27),
                  RB(NO_REG, 27), RB(NO_REG, 27),
                  RB(NO_REG, 27) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 19), RB(R_GPKL_INTR0_CLR, 19),
                    RB(R_GPKL_INTR0_RAW, 19), RB(R_GPKL_INTR0_STT, 19) },
            [1] = { RB(R_GPKL_INTR1_MSK, 19), RB(R_GPKL_INTR1_CLR, 19),
                    RB(R_GPKL_INTR1_RAW, 19), RB(R_GPKL_INTR1_STT, 19) },
        },
    },

    {
        .name = "L4",
        .o = RB(R_GPIJKL_O, 28), .oe = RB(R_GPIJKL_OE, 28),
        .i = RB(R_GPIJKL_I, 28), .ie = RB(R_GPIJKL_IE, 28),
        .ode = RB(NO_REG, 28),
        .pu = RB(R_GPIL_PU, 12), .pd = RB(R_GPIJKL_PD, 28),
        .func = { RB(R_FUNC1_IJKL_EN, 28), RB(R_FUNC2_IJKL_EN, 28),
                  RB(NO_REG, 28), RB(NO_REG, 28),
                  RB(NO_REG, 28) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 20), RB(R_GPKL_INTR0_CLR, 20),
                    RB(R_GPKL_INTR0_RAW, 20), RB(R_GPKL_INTR0_STT, 20) },
            [1] = { RB(R_GPKL_INTR1_MSK, 20), RB(R_GPKL_INTR1_CLR, 20),
                    RB(R_GPKL_INTR1_RAW, 20), RB(R_GPKL_INTR1_STT, 20) },
        },
    },

    {
        .name = "L5",
        .o = RB(R_GPIJKL_O, 29), .oe = RB(R_GPIJKL_OE, 29),
        .i = RB(R_GPIJKL_I, 29), .ie = RB(R_GPIJKL_IE, 29),
        .ode = RB(NO_REG, 29),
        .pu = RB(R_GPIL_PU, 13), .pd = RB(R_GPIJKL_PD, 29),
        .func = { RB(R_FUNC1_IJKL_EN, 29), RB(R_FUNC2_IJKL_EN, 29),
                  RB(NO_REG, 29), RB(NO_REG, 29),
                  RB(NO_REG, 29) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 21), RB(R_GPKL_INTR0_CLR, 21),
                    RB(R_GPKL_INTR0_RAW, 21), RB(R_GPKL_INTR0_STT, 21) },
            [1] = { RB(R_GPKL_INTR1_MSK, 21), RB(R_GPKL_INTR1_CLR, 21),
                    RB(R_GPKL_INTR1_RAW, 21), RB(R_GPKL_INTR1_STT, 21) },
        },
    },

    {
        .name = "L6",
        .o = RB(R_GPIJKL_O, 30), .oe = RB(R_GPIJKL_OE, 30),
        .i = RB(R_GPIJKL_I, 30), .ie = RB(R_GPIJKL_IE, 30),
        .ode = RB(NO_REG, 30),
        .pu = RB(R_GPIL_PU, 14), .pd = RB(R_GPIJKL_PD, 30),
        .func = { RB(R_FUNC1_IJKL_EN, 30), RB(R_FUNC2_IJKL_EN, 30),
                  RB(NO_REG, 30), RB(NO_REG, 30),
                  RB(NO_REG, 30) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 22), RB(R_GPKL_INTR0_CLR, 22),
                    RB(R_GPKL_INTR0_RAW, 22), RB(R_GPKL_INTR0_STT, 22) },
            [1] = { RB(R_GPKL_INTR1_MSK, 22), RB(R_GPKL_INTR1_CLR, 22),
                    RB(R_GPKL_INTR1_RAW, 22), RB(R_GPKL_INTR1_STT, 22) },
        },
    },

    {
        .name = "L7",
        .o = RB(R_GPIJKL_O, 31), .oe = RB(R_GPIJKL_OE, 31),
        .i = RB(R_GPIJKL_I, 31), .ie = RB(R_GPIJKL_IE, 31),
        .ode = RB(NO_REG, 31),
        .pu = RB(R_GPIL_PU, 15), .pd = RB(R_GPIJKL_PD, 31),
        .func = { RB(R_FUNC1_IJKL_EN, 31), RB(R_FUNC2_IJKL_EN, 31),
                  RB(NO_REG, 31), RB(NO_REG, 31),
                  RB(NO_REG, 31) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPKL_INTR0_MSK, 23), RB(R_GPKL_INTR0_CLR, 23),
                    RB(R_GPKL_INTR0_RAW, 23), RB(R_GPKL_INTR0_STT, 23) },
            [1] = { RB(R_GPKL_INTR1_MSK, 23), RB(R_GPKL_INTR1_CLR, 23),
                    RB(R_GPKL_INTR1_RAW, 23), RB(R_GPKL_INTR1_STT, 23) },
        },
    },

    {
        .name = "M0",
        .o = RB(R_GPMNOP_O, 0), .oe = RB(R_GPMNOP_OE, 0),
        .i = RB(R_GPMNOP_I, 0), .ie = RB(R_GPMNOP_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPMNOP_PU, 0), .pd = RB(R_GPMNOP_PD, 0),
        .func = { RB(R_FUNC1_MNOP_EN, 0), RB(R_FUNC2_MNOP_EN, 0),
                  RB(R_FUNC3_MNOP_EN, 0), RB(NO_REG, 0),
                  RB(NO_REG, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 0), RB(R_GPMN_INTR0_CLR, 0),
                    RB(R_GPMN_INTR0_RAW, 0), RB(R_GPMN_INTR0_STT, 0) },
            [1] = { RB(R_GPMN_INTR1_MSK, 0), RB(R_GPMN_INTR1_CLR, 0),
                    RB(R_GPMN_INTR1_RAW, 0), RB(R_GPMN_INTR1_STT, 0) },
        },
    },

    {
        .name = "M1",
        .o = RB(R_GPMNOP_O, 1), .oe = RB(R_GPMNOP_OE, 1),
        .i = RB(R_GPMNOP_I, 1), .ie = RB(R_GPMNOP_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPMNOP_PU, 1), .pd = RB(R_GPMNOP_PD, 1),
        .func = { RB(R_FUNC1_MNOP_EN, 1), RB(R_FUNC2_MNOP_EN, 1),
                  RB(R_FUNC3_MNOP_EN, 1), RB(NO_REG, 1),
                  RB(NO_REG, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 1), RB(R_GPMN_INTR0_CLR, 1),
                    RB(R_GPMN_INTR0_RAW, 1), RB(R_GPMN_INTR0_STT, 1) },
            [1] = { RB(R_GPMN_INTR1_MSK, 1), RB(R_GPMN_INTR1_CLR, 1),
                    RB(R_GPMN_INTR1_RAW, 1), RB(R_GPMN_INTR1_STT, 1) },
        },
    },

    {
        .name = "M2",
        .o = RB(R_GPMNOP_O, 2), .oe = RB(R_GPMNOP_OE, 2),
        .i = RB(R_GPMNOP_I, 2), .ie = RB(R_GPMNOP_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPMNOP_PU, 2), .pd = RB(R_GPMNOP_PD, 2),
        .func = { RB(R_FUNC1_MNOP_EN, 2), RB(R_FUNC2_MNOP_EN, 2),
                  RB(R_FUNC3_MNOP_EN, 2), RB(NO_REG, 2),
                  RB(NO_REG, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 2), RB(R_GPMN_INTR0_CLR, 2),
                    RB(R_GPMN_INTR0_RAW, 2), RB(R_GPMN_INTR0_STT, 2) },
            [1] = { RB(R_GPMN_INTR1_MSK, 2), RB(R_GPMN_INTR1_CLR, 2),
                    RB(R_GPMN_INTR1_RAW, 2), RB(R_GPMN_INTR1_STT, 2) },
        },
    },

    {
        .name = "M3",
        .o = RB(R_GPMNOP_O, 3), .oe = RB(R_GPMNOP_OE, 3),
        .i = RB(R_GPMNOP_I, 3), .ie = RB(R_GPMNOP_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPMNOP_PU, 3), .pd = RB(R_GPMNOP_PD, 3),
        .func = { RB(R_FUNC1_MNOP_EN, 3), RB(R_FUNC2_MNOP_EN, 3),
                  RB(R_FUNC3_MNOP_EN, 3), RB(NO_REG, 3),
                  RB(NO_REG, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 3), RB(R_GPMN_INTR0_CLR, 3),
                    RB(R_GPMN_INTR0_RAW, 3), RB(R_GPMN_INTR0_STT, 3) },
            [1] = { RB(R_GPMN_INTR1_MSK, 3), RB(R_GPMN_INTR1_CLR, 3),
                    RB(R_GPMN_INTR1_RAW, 3), RB(R_GPMN_INTR1_STT, 3) },
        },
    },

    {
        .name = "M4",
        .o = RB(R_GPMNOP_O, 4), .oe = RB(R_GPMNOP_OE, 4),
        .i = RB(R_GPMNOP_I, 4), .ie = RB(R_GPMNOP_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPMNOP_PU, 4), .pd = RB(R_GPMNOP_PD, 4),
        .func = { RB(R_FUNC1_MNOP_EN, 4), RB(R_FUNC2_MNOP_EN, 4),
                  RB(R_FUNC3_MNOP_EN, 4), RB(NO_REG, 4),
                  RB(NO_REG, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 4), RB(R_GPMN_INTR0_CLR, 4),
                    RB(R_GPMN_INTR0_RAW, 4), RB(R_GPMN_INTR0_STT, 4) },
            [1] = { RB(R_GPMN_INTR1_MSK, 4), RB(R_GPMN_INTR1_CLR, 4),
                    RB(R_GPMN_INTR1_RAW, 4), RB(R_GPMN_INTR1_STT, 4) },
        },
    },

    {
        .name = "M5",
        .o = RB(R_GPMNOP_O, 5), .oe = RB(R_GPMNOP_OE, 5),
        .i = RB(R_GPMNOP_I, 5), .ie = RB(R_GPMNOP_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPMNOP_PU, 5), .pd = RB(R_GPMNOP_PD, 5),
        .func = { RB(R_FUNC1_MNOP_EN, 5), RB(R_FUNC2_MNOP_EN, 5),
                  RB(R_FUNC3_MNOP_EN, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 5), RB(R_GPMN_INTR0_CLR, 5),
                    RB(R_GPMN_INTR0_RAW, 5), RB(R_GPMN_INTR0_STT, 5) },
            [1] = { RB(R_GPMN_INTR1_MSK, 5), RB(R_GPMN_INTR1_CLR, 5),
                    RB(R_GPMN_INTR1_RAW, 5), RB(R_GPMN_INTR1_STT, 5) },
        },
    },

    {
        .name = "M6",
        .o = RB(R_GPMNOP_O, 6), .oe = RB(R_GPMNOP_OE, 6),
        .i = RB(R_GPMNOP_I, 6), .ie = RB(R_GPMNOP_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPMNOP_PU, 6), .pd = RB(R_GPMNOP_PD, 6),
        .func = { RB(R_FUNC1_MNOP_EN, 6), RB(R_FUNC2_MNOP_EN, 6),
                  RB(R_FUNC3_MNOP_EN, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 6), RB(R_GPMN_INTR0_CLR, 6),
                    RB(R_GPMN_INTR0_RAW, 6), RB(R_GPMN_INTR0_STT, 6) },
            [1] = { RB(R_GPMN_INTR1_MSK, 6), RB(R_GPMN_INTR1_CLR, 6),
                    RB(R_GPMN_INTR1_RAW, 6), RB(R_GPMN_INTR1_STT, 6) },
        },
    },

    {
        .name = "M7",
        .o = RB(R_GPMNOP_O, 7), .oe = RB(R_GPMNOP_OE, 7),
        .i = RB(R_GPMNOP_I, 7), .ie = RB(R_GPMNOP_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPMNOP_PU, 7), .pd = RB(R_GPMNOP_PD, 7),
        .func = { RB(R_FUNC1_MNOP_EN, 7), RB(R_FUNC2_MNOP_EN, 7),
                  RB(R_FUNC3_MNOP_EN, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 7), RB(R_GPMN_INTR0_CLR, 7),
                    RB(R_GPMN_INTR0_RAW, 7), RB(R_GPMN_INTR0_STT, 7) },
            [1] = { RB(R_GPMN_INTR1_MSK, 7), RB(R_GPMN_INTR1_CLR, 7),
                    RB(R_GPMN_INTR1_RAW, 7), RB(R_GPMN_INTR1_STT, 7) },
        },
    },

    {
        .name = "N0",
        .o = RB(R_GPMNOP_O, 8), .oe = RB(R_GPMNOP_OE, 8),
        .i = RB(R_GPMNOP_I, 8), .ie = RB(R_GPMNOP_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPMNOP_PU, 8), .pd = RB(R_GPMNOP_PD, 8),
        .func = { RB(R_FUNC1_MNOP_EN, 8), RB(R_FUNC2_MNOP_EN, 8),
                  RB(R_FUNC3_MNOP_EN, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 16), RB(R_GPMN_INTR0_CLR, 16),
                    RB(R_GPMN_INTR0_RAW, 16), RB(R_GPMN_INTR0_STT, 16) },
            [1] = { RB(R_GPMN_INTR1_MSK, 16), RB(R_GPMN_INTR1_CLR, 16),
                    RB(R_GPMN_INTR1_RAW, 16), RB(R_GPMN_INTR1_STT, 16) },
        },
    },

    {
        .name = "N1",
        .o = RB(R_GPMNOP_O, 9), .oe = RB(R_GPMNOP_OE, 9),
        .i = RB(R_GPMNOP_I, 9), .ie = RB(R_GPMNOP_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPMNOP_PU, 9), .pd = RB(R_GPMNOP_PD, 9),
        .func = { RB(R_FUNC1_MNOP_EN, 9), RB(R_FUNC2_MNOP_EN, 9),
                  RB(R_FUNC3_MNOP_EN, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 17), RB(R_GPMN_INTR0_CLR, 17),
                    RB(R_GPMN_INTR0_RAW, 17), RB(R_GPMN_INTR0_STT, 17) },
            [1] = { RB(R_GPMN_INTR1_MSK, 17), RB(R_GPMN_INTR1_CLR, 17),
                    RB(R_GPMN_INTR1_RAW, 17), RB(R_GPMN_INTR1_STT, 17) },
        },
    },

    {
        .name = "N2",
        .o = RB(R_GPMNOP_O, 10), .oe = RB(R_GPMNOP_OE, 10),
        .i = RB(R_GPMNOP_I, 10), .ie = RB(R_GPMNOP_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPMNOP_PU, 10), .pd = RB(R_GPMNOP_PD, 10),
        .func = { RB(R_FUNC1_MNOP_EN, 10), RB(R_FUNC2_MNOP_EN, 10),
                  RB(R_FUNC3_MNOP_EN, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 18), RB(R_GPMN_INTR0_CLR, 18),
                    RB(R_GPMN_INTR0_RAW, 18), RB(R_GPMN_INTR0_STT, 18) },
            [1] = { RB(R_GPMN_INTR1_MSK, 18), RB(R_GPMN_INTR1_CLR, 18),
                    RB(R_GPMN_INTR1_RAW, 18), RB(R_GPMN_INTR1_STT, 18) },
        },
    },

    {
        .name = "N3",
        .o = RB(R_GPMNOP_O, 11), .oe = RB(R_GPMNOP_OE, 11),
        .i = RB(R_GPMNOP_I, 11), .ie = RB(R_GPMNOP_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPMNOP_PU, 11), .pd = RB(R_GPMNOP_PD, 11),
        .func = { RB(R_FUNC1_MNOP_EN, 11), RB(R_FUNC2_MNOP_EN, 11),
                  RB(R_FUNC3_MNOP_EN, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 19), RB(R_GPMN_INTR0_CLR, 19),
                    RB(R_GPMN_INTR0_RAW, 19), RB(R_GPMN_INTR0_STT, 19) },
            [1] = { RB(R_GPMN_INTR1_MSK, 19), RB(R_GPMN_INTR1_CLR, 19),
                    RB(R_GPMN_INTR1_RAW, 19), RB(R_GPMN_INTR1_STT, 19) },
        },
    },

    {
        .name = "N4",
        .o = RB(R_GPMNOP_O, 12), .oe = RB(R_GPMNOP_OE, 12),
        .i = RB(R_GPMNOP_I, 12), .ie = RB(R_GPMNOP_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPMNOP_PU, 12), .pd = RB(R_GPMNOP_PD, 12),
        .func = { RB(R_FUNC1_MNOP_EN, 12), RB(R_FUNC2_MNOP_EN, 12),
                  RB(R_FUNC3_MNOP_EN, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 20), RB(R_GPMN_INTR0_CLR, 20),
                    RB(R_GPMN_INTR0_RAW, 20), RB(R_GPMN_INTR0_STT, 20) },
            [1] = { RB(R_GPMN_INTR1_MSK, 20), RB(R_GPMN_INTR1_CLR, 20),
                    RB(R_GPMN_INTR1_RAW, 20), RB(R_GPMN_INTR1_STT, 20) },
        },
    },

    {
        .name = "N5",
        .o = RB(R_GPMNOP_O, 13), .oe = RB(R_GPMNOP_OE, 13),
        .i = RB(R_GPMNOP_I, 13), .ie = RB(R_GPMNOP_IE, 13),
        .ode = RB(NO_REG, 13),
        .pu = RB(R_GPMNOP_PU, 13), .pd = RB(R_GPMNOP_PD, 13),
        .func = { RB(R_FUNC1_MNOP_EN, 13), RB(R_FUNC2_MNOP_EN, 13),
                  RB(R_FUNC3_MNOP_EN, 13), RB(NO_REG, 13),
                  RB(NO_REG, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 21), RB(R_GPMN_INTR0_CLR, 21),
                    RB(R_GPMN_INTR0_RAW, 21), RB(R_GPMN_INTR0_STT, 21) },
            [1] = { RB(R_GPMN_INTR1_MSK, 21), RB(R_GPMN_INTR1_CLR, 21),
                    RB(R_GPMN_INTR1_RAW, 21), RB(R_GPMN_INTR1_STT, 21) },
        },
    },

    {
        .name = "N6",
        .o = RB(R_GPMNOP_O, 14), .oe = RB(R_GPMNOP_OE, 14),
        .i = RB(R_GPMNOP_I, 14), .ie = RB(R_GPMNOP_IE, 14),
        .ode = RB(NO_REG, 14),
        .pu = RB(R_GPMNOP_PU, 14), .pd = RB(R_GPMNOP_PD, 14),
        .func = { RB(R_FUNC1_MNOP_EN, 14), RB(R_FUNC2_MNOP_EN, 14),
                  RB(R_FUNC3_MNOP_EN, 14), RB(NO_REG, 14),
                  RB(NO_REG, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 22), RB(R_GPMN_INTR0_CLR, 22),
                    RB(R_GPMN_INTR0_RAW, 22), RB(R_GPMN_INTR0_STT, 22) },
            [1] = { RB(R_GPMN_INTR1_MSK, 22), RB(R_GPMN_INTR1_CLR, 22),
                    RB(R_GPMN_INTR1_RAW, 22), RB(R_GPMN_INTR1_STT, 22) },
        },
    },

    {
        .name = "N7",
        .o = RB(R_GPMNOP_O, 15), .oe = RB(R_GPMNOP_OE, 15),
        .i = RB(R_GPMNOP_I, 15), .ie = RB(R_GPMNOP_IE, 15),
        .ode = RB(NO_REG, 15),
        .pu = RB(R_GPMNOP_PU, 15), .pd = RB(R_GPMNOP_PD, 15),
        .func = { RB(R_FUNC1_MNOP_EN, 15), RB(R_FUNC2_MNOP_EN, 15),
                  RB(R_FUNC3_MNOP_EN, 15), RB(NO_REG, 15),
                  RB(NO_REG, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPMN_INTR0_MSK, 23), RB(R_GPMN_INTR0_CLR, 23),
                    RB(R_GPMN_INTR0_RAW, 23), RB(R_GPMN_INTR0_STT, 23) },
            [1] = { RB(R_GPMN_INTR1_MSK, 23), RB(R_GPMN_INTR1_CLR, 23),
                    RB(R_GPMN_INTR1_RAW, 23), RB(R_GPMN_INTR1_STT, 23) },
        },
    },

    {
        .name = "O0",
        .o = RB(R_GPMNOP_O, 16), .oe = RB(R_GPMNOP_OE, 16),
        .i = RB(R_GPMNOP_I, 16), .ie = RB(R_GPMNOP_IE, 16),
        .ode = RB(NO_REG, 16),
        .pu = RB(R_GPMNOP_PU, 16), .pd = RB(R_GPMNOP_PD, 16),
        .func = { RB(R_FUNC1_MNOP_EN, 16), RB(NO_REG, 16),
                  RB(R_FUNC3_MNOP_EN, 16), RB(R_FUNC4_MNOP_EN, 16),
                  RB(NO_REG, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 0), RB(R_GPOP_INTR0_CLR, 0),
                    RB(R_GPOP_INTR0_RAW, 0), RB(R_GPOP_INTR0_STT, 0) },
            [1] = { RB(R_GPOP_INTR1_MSK, 0), RB(R_GPOP_INTR1_CLR, 0),
                    RB(R_GPOP_INTR1_RAW, 0), RB(R_GPOP_INTR1_STT, 0) },
        },
    },

    {
        .name = "O1",
        .o = RB(R_GPMNOP_O, 17), .oe = RB(R_GPMNOP_OE, 17),
        .i = RB(R_GPMNOP_I, 17), .ie = RB(R_GPMNOP_IE, 17),
        .ode = RB(NO_REG, 17),
        .pu = RB(R_GPMNOP_PU, 17), .pd = RB(R_GPMNOP_PD, 17),
        .func = { RB(R_FUNC1_MNOP_EN, 17), RB(NO_REG, 17),
                  RB(R_FUNC3_MNOP_EN, 17), RB(R_FUNC4_MNOP_EN, 17),
                  RB(NO_REG, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 1), RB(R_GPOP_INTR0_CLR, 1),
                    RB(R_GPOP_INTR0_RAW, 1), RB(R_GPOP_INTR0_STT, 1) },
            [1] = { RB(R_GPOP_INTR1_MSK, 1), RB(R_GPOP_INTR1_CLR, 1),
                    RB(R_GPOP_INTR1_RAW, 1), RB(R_GPOP_INTR1_STT, 1) },
        },
    },

    {
        .name = "O2",
        .o = RB(R_GPMNOP_O, 18), .oe = RB(R_GPMNOP_OE, 18),
        .i = RB(R_GPMNOP_I, 18), .ie = RB(R_GPMNOP_IE, 18),
        .ode = RB(NO_REG, 18),
        .pu = RB(R_GPMNOP_PU, 18), .pd = RB(R_GPMNOP_PD, 18),
        .func = { RB(R_FUNC1_MNOP_EN, 18), RB(NO_REG, 18),
                  RB(R_FUNC3_MNOP_EN, 18), RB(R_FUNC4_MNOP_EN, 18),
                  RB(NO_REG, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 2), RB(R_GPOP_INTR0_CLR, 2),
                    RB(R_GPOP_INTR0_RAW, 2), RB(R_GPOP_INTR0_STT, 2) },
            [1] = { RB(R_GPOP_INTR1_MSK, 2), RB(R_GPOP_INTR1_CLR, 2),
                    RB(R_GPOP_INTR1_RAW, 2), RB(R_GPOP_INTR1_STT, 2) },
        },
    },

    {
        .name = "O3",
        .o = RB(R_GPMNOP_O, 19), .oe = RB(R_GPMNOP_OE, 19),
        .i = RB(R_GPMNOP_I, 19), .ie = RB(R_GPMNOP_IE, 19),
        .ode = RB(NO_REG, 19),
        .pu = RB(R_GPMNOP_PU, 19), .pd = RB(R_GPMNOP_PD, 19),
        .func = { RB(R_FUNC1_MNOP_EN, 19), RB(NO_REG, 19),
                  RB(R_FUNC3_MNOP_EN, 19), RB(R_FUNC4_MNOP_EN, 19),
                  RB(NO_REG, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 3), RB(R_GPOP_INTR0_CLR, 3),
                    RB(R_GPOP_INTR0_RAW, 3), RB(R_GPOP_INTR0_STT, 3) },
            [1] = { RB(R_GPOP_INTR1_MSK, 3), RB(R_GPOP_INTR1_CLR, 3),
                    RB(R_GPOP_INTR1_RAW, 3), RB(R_GPOP_INTR1_STT, 3) },
        },
    },

    {
        .name = "O4",
        .o = RB(R_GPMNOP_O, 20), .oe = RB(R_GPMNOP_OE, 20),
        .i = RB(R_GPMNOP_I, 20), .ie = RB(R_GPMNOP_IE, 20),
        .ode = RB(NO_REG, 20),
        .pu = RB(R_GPMNOP_PU, 20), .pd = RB(R_GPMNOP_PD, 20),
        .func = { RB(R_FUNC1_MNOP_EN, 20), RB(NO_REG, 20),
                  RB(R_FUNC3_MNOP_EN, 20), RB(R_FUNC4_MNOP_EN, 20),
                  RB(NO_REG, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 4), RB(R_GPOP_INTR0_CLR, 4),
                    RB(R_GPOP_INTR0_RAW, 4), RB(R_GPOP_INTR0_STT, 4) },
            [1] = { RB(R_GPOP_INTR1_MSK, 4), RB(R_GPOP_INTR1_CLR, 4),
                    RB(R_GPOP_INTR1_RAW, 4), RB(R_GPOP_INTR1_STT, 4) },
        },
    },

    {
        .name = "O5",
        .o = RB(R_GPMNOP_O, 21), .oe = RB(R_GPMNOP_OE, 21),
        .i = RB(R_GPMNOP_I, 21), .ie = RB(R_GPMNOP_IE, 21),
        .ode = RB(NO_REG, 21),
        .pu = RB(R_GPMNOP_PU, 21), .pd = RB(R_GPMNOP_PD, 21),
        .func = { RB(R_FUNC1_MNOP_EN, 21), RB(NO_REG, 21),
                  RB(R_FUNC3_MNOP_EN, 21), RB(R_FUNC4_MNOP_EN, 21),
                  RB(NO_REG, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 5), RB(R_GPOP_INTR0_CLR, 5),
                    RB(R_GPOP_INTR0_RAW, 5), RB(R_GPOP_INTR0_STT, 5) },
            [1] = { RB(R_GPOP_INTR1_MSK, 5), RB(R_GPOP_INTR1_CLR, 5),
                    RB(R_GPOP_INTR1_RAW, 5), RB(R_GPOP_INTR1_STT, 5) },
        },
    },

    {
        .name = "O6",
        .o = RB(R_GPMNOP_O, 22), .oe = RB(R_GPMNOP_OE, 22),
        .i = RB(R_GPMNOP_I, 22), .ie = RB(R_GPMNOP_IE, 22),
        .ode = RB(NO_REG, 22),
        .pu = RB(R_GPMNOP_PU, 22), .pd = RB(R_GPMNOP_PD, 22),
        .func = { RB(R_FUNC1_MNOP_EN, 22), RB(NO_REG, 22),
                  RB(R_FUNC3_MNOP_EN, 22), RB(R_FUNC4_MNOP_EN, 22),
                  RB(NO_REG, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 6), RB(R_GPOP_INTR0_CLR, 6),
                    RB(R_GPOP_INTR0_RAW, 6), RB(R_GPOP_INTR0_STT, 6) },
            [1] = { RB(R_GPOP_INTR1_MSK, 6), RB(R_GPOP_INTR1_CLR, 6),
                    RB(R_GPOP_INTR1_RAW, 6), RB(R_GPOP_INTR1_STT, 6) },
        },
    },

    {
        .name = "O7",
        .o = RB(R_GPMNOP_O, 23), .oe = RB(R_GPMNOP_OE, 23),
        .i = RB(R_GPMNOP_I, 23), .ie = RB(R_GPMNOP_IE, 23),
        .ode = RB(NO_REG, 23),
        .pu = RB(R_GPMNOP_PU, 23), .pd = RB(R_GPMNOP_PD, 23),
        .func = { RB(R_FUNC1_MNOP_EN, 23), RB(NO_REG, 23),
                  RB(R_FUNC3_MNOP_EN, 23), RB(R_FUNC4_MNOP_EN, 23),
                  RB(NO_REG, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 7), RB(R_GPOP_INTR0_CLR, 7),
                    RB(R_GPOP_INTR0_RAW, 7), RB(R_GPOP_INTR0_STT, 7) },
            [1] = { RB(R_GPOP_INTR1_MSK, 7), RB(R_GPOP_INTR1_CLR, 7),
                    RB(R_GPOP_INTR1_RAW, 7), RB(R_GPOP_INTR1_STT, 7) },
        },
    },

    {
        .name = "P0",
        .o = RB(R_GPMNOP_O, 24), .oe = RB(R_GPMNOP_OE, 24),
        .i = RB(R_GPMNOP_I, 24), .ie = RB(R_GPMNOP_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPMNOP_PU, 24), .pd = RB(R_GPMNOP_PD, 24),
        .func = { RB(R_FUNC1_MNOP_EN, 24), RB(NO_REG, 24),
                  RB(NO_REG, 24), RB(R_FUNC4_MNOP_EN, 24),
                  RB(R_FUNC5_MNOP_EN, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 16), RB(R_GPOP_INTR0_CLR, 16),
                    RB(R_GPOP_INTR0_RAW, 16), RB(R_GPOP_INTR0_STT, 16) },
            [1] = { RB(R_GPOP_INTR1_MSK, 16), RB(R_GPOP_INTR1_CLR, 16),
                    RB(R_GPOP_INTR1_RAW, 16), RB(R_GPOP_INTR1_STT, 16) },
        },
    },

    {
        .name = "P1",
        .o = RB(R_GPMNOP_O, 25), .oe = RB(R_GPMNOP_OE, 25),
        .i = RB(R_GPMNOP_I, 25), .ie = RB(R_GPMNOP_IE, 25),
        .ode = RB(NO_REG, 25),
        .pu = RB(R_GPMNOP_PU, 25), .pd = RB(R_GPMNOP_PD, 25),
        .func = { RB(R_FUNC1_MNOP_EN, 25), RB(NO_REG, 25),
                  RB(NO_REG, 25), RB(R_FUNC4_MNOP_EN, 25),
                  RB(R_FUNC5_MNOP_EN, 25) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 17), RB(R_GPOP_INTR0_CLR, 17),
                    RB(R_GPOP_INTR0_RAW, 17), RB(R_GPOP_INTR0_STT, 17) },
            [1] = { RB(R_GPOP_INTR1_MSK, 17), RB(R_GPOP_INTR1_CLR, 17),
                    RB(R_GPOP_INTR1_RAW, 17), RB(R_GPOP_INTR1_STT, 17) },
        },
    },

    {
        .name = "P2",
        .o = RB(R_GPMNOP_O, 26), .oe = RB(R_GPMNOP_OE, 26),
        .i = RB(R_GPMNOP_I, 26), .ie = RB(R_GPMNOP_IE, 26),
        .ode = RB(NO_REG, 26),
        .pu = RB(R_GPMNOP_PU, 26), .pd = RB(R_GPMNOP_PD, 26),
        .func = { RB(R_FUNC1_MNOP_EN, 26), RB(NO_REG, 26),
                  RB(NO_REG, 26), RB(R_FUNC4_MNOP_EN, 26),
                  RB(R_FUNC5_MNOP_EN, 26) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 18), RB(R_GPOP_INTR0_CLR, 18),
                    RB(R_GPOP_INTR0_RAW, 18), RB(R_GPOP_INTR0_STT, 18) },
            [1] = { RB(R_GPOP_INTR1_MSK, 18), RB(R_GPOP_INTR1_CLR, 18),
                    RB(R_GPOP_INTR1_RAW, 18), RB(R_GPOP_INTR1_STT, 18) },
        },
    },

    {
        .name = "P3",
        .o = RB(R_GPMNOP_O, 27), .oe = RB(R_GPMNOP_OE, 27),
        .i = RB(R_GPMNOP_I, 27), .ie = RB(R_GPMNOP_IE, 27),
        .ode = RB(NO_REG, 27),
        .pu = RB(R_GPMNOP_PU, 27), .pd = RB(R_GPMNOP_PD, 27),
        .func = { RB(R_FUNC1_MNOP_EN, 27), RB(NO_REG, 27),
                  RB(NO_REG, 27), RB(R_FUNC4_MNOP_EN, 27),
                  RB(R_FUNC5_MNOP_EN, 27) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 19), RB(R_GPOP_INTR0_CLR, 19),
                    RB(R_GPOP_INTR0_RAW, 19), RB(R_GPOP_INTR0_STT, 19) },
            [1] = { RB(R_GPOP_INTR1_MSK, 19), RB(R_GPOP_INTR1_CLR, 19),
                    RB(R_GPOP_INTR1_RAW, 19), RB(R_GPOP_INTR1_STT, 19) },
        },
    },

    {
        .name = "P4",
        .o = RB(R_GPMNOP_O, 28), .oe = RB(R_GPMNOP_OE, 28),
        .i = RB(R_GPMNOP_I, 28), .ie = RB(R_GPMNOP_IE, 28),
        .ode = RB(NO_REG, 28),
        .pu = RB(R_GPMNOP_PU, 28), .pd = RB(R_GPMNOP_PD, 28),
        .func = { RB(R_FUNC1_MNOP_EN, 28), RB(NO_REG, 28),
                  RB(NO_REG, 28), RB(R_FUNC4_MNOP_EN, 28),
                  RB(R_FUNC5_MNOP_EN, 28) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 20), RB(R_GPOP_INTR0_CLR, 20),
                    RB(R_GPOP_INTR0_RAW, 20), RB(R_GPOP_INTR0_STT, 20) },
            [1] = { RB(R_GPOP_INTR1_MSK, 20), RB(R_GPOP_INTR1_CLR, 20),
                    RB(R_GPOP_INTR1_RAW, 20), RB(R_GPOP_INTR1_STT, 20) },
        },
    },

    {
        .name = "P5",
        .o = RB(R_GPMNOP_O, 29), .oe = RB(R_GPMNOP_OE, 29),
        .i = RB(R_GPMNOP_I, 29), .ie = RB(R_GPMNOP_IE, 29),
        .ode = RB(NO_REG, 29),
        .pu = RB(R_GPMNOP_PU, 29), .pd = RB(R_GPMNOP_PD, 29),
        .func = { RB(R_FUNC1_MNOP_EN, 29), RB(NO_REG, 29),
                  RB(NO_REG, 29), RB(R_FUNC4_MNOP_EN, 29),
                  RB(R_FUNC5_MNOP_EN, 29) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 21), RB(R_GPOP_INTR0_CLR, 21),
                    RB(R_GPOP_INTR0_RAW, 21), RB(R_GPOP_INTR0_STT, 21) },
            [1] = { RB(R_GPOP_INTR1_MSK, 21), RB(R_GPOP_INTR1_CLR, 21),
                    RB(R_GPOP_INTR1_RAW, 21), RB(R_GPOP_INTR1_STT, 21) },
        },
    },

    {
        .name = "P6",
        .o = RB(R_GPMNOP_O, 30), .oe = RB(R_GPMNOP_OE, 30),
        .i = RB(R_GPMNOP_I, 30), .ie = RB(R_GPMNOP_IE, 30),
        .ode = RB(NO_REG, 30),
        .pu = RB(R_GPMNOP_PU, 30), .pd = RB(R_GPMNOP_PD, 30),
        .func = { RB(R_FUNC1_MNOP_EN, 30), RB(NO_REG, 30),
                  RB(NO_REG, 30), RB(R_FUNC4_MNOP_EN, 30),
                  RB(R_FUNC5_MNOP_EN, 30) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 22), RB(R_GPOP_INTR0_CLR, 22),
                    RB(R_GPOP_INTR0_RAW, 22), RB(R_GPOP_INTR0_STT, 22) },
            [1] = { RB(R_GPOP_INTR1_MSK, 22), RB(R_GPOP_INTR1_CLR, 22),
                    RB(R_GPOP_INTR1_RAW, 22), RB(R_GPOP_INTR1_STT, 22) },
        },
    },

    {
        .name = "P7",
        .o = RB(R_GPMNOP_O, 31), .oe = RB(R_GPMNOP_OE, 31),
        .i = RB(R_GPMNOP_I, 31), .ie = RB(R_GPMNOP_IE, 31),
        .ode = RB(NO_REG, 31),
        .pu = RB(R_GPMNOP_PU, 31), .pd = RB(R_GPMNOP_PD, 31),
        .func = { RB(R_FUNC1_MNOP_EN, 31), RB(NO_REG, 31),
                  RB(NO_REG, 31), RB(R_FUNC4_MNOP_EN, 31),
                  RB(R_FUNC5_MNOP_EN, 31) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPOP_INTR0_MSK, 23), RB(R_GPOP_INTR0_CLR, 23),
                    RB(R_GPOP_INTR0_RAW, 23), RB(R_GPOP_INTR0_STT, 23) },
            [1] = { RB(R_GPOP_INTR1_MSK, 23), RB(R_GPOP_INTR1_CLR, 23),
                    RB(R_GPOP_INTR1_RAW, 23), RB(R_GPOP_INTR1_STT, 23) },
        },
    },

    {
        .name = "Q0",
        .o = RB(R_GPQRST_O, 0), .oe = RB(R_GPQRST_OE, 0),
        .i = RB(R_GPQRST_I, 0), .ie = RB(R_GPQRST_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPQRST_PU, 0), .pd = RB(R_GPQRST_PD, 0),
        .func = { RB(R_FUNC1_QRST_EN, 0), RB(R_FUNC2_QRST_EN, 0),
                  RB(NO_REG, 0), RB(NO_REG, 0),
                  RB(NO_REG, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 0), RB(R_GPQR_INTR0_CLR, 0),
                    RB(R_GPQR_INTR0_RAW, 0), RB(R_GPQR_INTR0_STT, 0) },
            [1] = { RB(R_GPQR_INTR1_MSK, 0), RB(R_GPQR_INTR1_CLR, 0),
                    RB(R_GPQR_INTR1_RAW, 0), RB(R_GPQR_INTR1_STT, 0) },
        },
    },

    {
        .name = "Q1",
        .o = RB(R_GPQRST_O, 1), .oe = RB(R_GPQRST_OE, 1),
        .i = RB(R_GPQRST_I, 1), .ie = RB(R_GPQRST_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPQRST_PU, 1), .pd = RB(R_GPQRST_PD, 1),
        .func = { RB(R_FUNC1_QRST_EN, 1), RB(R_FUNC2_QRST_EN, 1),
                  RB(NO_REG, 1), RB(NO_REG, 1),
                  RB(NO_REG, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 1), RB(R_GPQR_INTR0_CLR, 1),
                    RB(R_GPQR_INTR0_RAW, 1), RB(R_GPQR_INTR0_STT, 1) },
            [1] = { RB(R_GPQR_INTR1_MSK, 1), RB(R_GPQR_INTR1_CLR, 1),
                    RB(R_GPQR_INTR1_RAW, 1), RB(R_GPQR_INTR1_STT, 1) },
        },
    },

    {
        .name = "Q2",
        .o = RB(R_GPQRST_O, 2), .oe = RB(R_GPQRST_OE, 2),
        .i = RB(R_GPQRST_I, 2), .ie = RB(R_GPQRST_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPQRST_PU, 2), .pd = RB(R_GPQRST_PD, 2),
        .func = { RB(R_FUNC1_QRST_EN, 2), RB(R_FUNC2_QRST_EN, 2),
                  RB(NO_REG, 2), RB(NO_REG, 2),
                  RB(NO_REG, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 2), RB(R_GPQR_INTR0_CLR, 2),
                    RB(R_GPQR_INTR0_RAW, 2), RB(R_GPQR_INTR0_STT, 2) },
            [1] = { RB(R_GPQR_INTR1_MSK, 2), RB(R_GPQR_INTR1_CLR, 2),
                    RB(R_GPQR_INTR1_RAW, 2), RB(R_GPQR_INTR1_STT, 2) },
        },
    },

    {
        .name = "Q3",
        .o = RB(R_GPQRST_O, 3), .oe = RB(R_GPQRST_OE, 3),
        .i = RB(R_GPQRST_I, 3), .ie = RB(R_GPQRST_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPQRST_PU, 3), .pd = RB(R_GPQRST_PD, 3),
        .func = { RB(R_FUNC1_QRST_EN, 3), RB(R_FUNC2_QRST_EN, 3),
                  RB(NO_REG, 3), RB(NO_REG, 3),
                  RB(NO_REG, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 3), RB(R_GPQR_INTR0_CLR, 3),
                    RB(R_GPQR_INTR0_RAW, 3), RB(R_GPQR_INTR0_STT, 3) },
            [1] = { RB(R_GPQR_INTR1_MSK, 3), RB(R_GPQR_INTR1_CLR, 3),
                    RB(R_GPQR_INTR1_RAW, 3), RB(R_GPQR_INTR1_STT, 3) },
        },
    },

    {
        .name = "Q4",
        .o = RB(R_GPQRST_O, 4), .oe = RB(R_GPQRST_OE, 4),
        .i = RB(R_GPQRST_I, 4), .ie = RB(R_GPQRST_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPQRST_PU, 4), .pd = RB(R_GPQRST_PD, 4),
        .func = { RB(R_FUNC1_QRST_EN, 4), RB(R_FUNC2_QRST_EN, 4),
                  RB(NO_REG, 4), RB(NO_REG, 4),
                  RB(NO_REG, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 4), RB(R_GPQR_INTR0_CLR, 4),
                    RB(R_GPQR_INTR0_RAW, 4), RB(R_GPQR_INTR0_STT, 4) },
            [1] = { RB(R_GPQR_INTR1_MSK, 4), RB(R_GPQR_INTR1_CLR, 4),
                    RB(R_GPQR_INTR1_RAW, 4), RB(R_GPQR_INTR1_STT, 4) },
        },
    },

    {
        .name = "Q5",
        .o = RB(R_GPQRST_O, 5), .oe = RB(R_GPQRST_OE, 5),
        .i = RB(R_GPQRST_I, 5), .ie = RB(R_GPQRST_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPQRST_PU, 5), .pd = RB(R_GPQRST_PD, 5),
        .func = { RB(R_FUNC1_QRST_EN, 5), RB(R_FUNC2_QRST_EN, 5),
                  RB(NO_REG, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 5), RB(R_GPQR_INTR0_CLR, 5),
                    RB(R_GPQR_INTR0_RAW, 5), RB(R_GPQR_INTR0_STT, 5) },
            [1] = { RB(R_GPQR_INTR1_MSK, 5), RB(R_GPQR_INTR1_CLR, 5),
                    RB(R_GPQR_INTR1_RAW, 5), RB(R_GPQR_INTR1_STT, 5) },
        },
    },

    {
        .name = "Q6",
        .o = RB(R_GPQRST_O, 6), .oe = RB(R_GPQRST_OE, 6),
        .i = RB(R_GPQRST_I, 6), .ie = RB(R_GPQRST_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPQRST_PU, 6), .pd = RB(R_GPQRST_PD, 6),
        .func = { RB(R_FUNC1_QRST_EN, 6), RB(R_FUNC2_QRST_EN, 6),
                  RB(NO_REG, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 6), RB(R_GPQR_INTR0_CLR, 6),
                    RB(R_GPQR_INTR0_RAW, 6), RB(R_GPQR_INTR0_STT, 6) },
            [1] = { RB(R_GPQR_INTR1_MSK, 6), RB(R_GPQR_INTR1_CLR, 6),
                    RB(R_GPQR_INTR1_RAW, 6), RB(R_GPQR_INTR1_STT, 6) },
        },
    },

    {
        .name = "Q7",
        .o = RB(R_GPQRST_O, 7), .oe = RB(R_GPQRST_OE, 7),
        .i = RB(R_GPQRST_I, 7), .ie = RB(R_GPQRST_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPQRST_PU, 7), .pd = RB(R_GPQRST_PD, 7),
        .func = { RB(R_FUNC1_QRST_EN, 7), RB(R_FUNC2_QRST_EN, 7),
                  RB(NO_REG, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 7), RB(R_GPQR_INTR0_CLR, 7),
                    RB(R_GPQR_INTR0_RAW, 7), RB(R_GPQR_INTR0_STT, 7) },
            [1] = { RB(R_GPQR_INTR1_MSK, 7), RB(R_GPQR_INTR1_CLR, 7),
                    RB(R_GPQR_INTR1_RAW, 7), RB(R_GPQR_INTR1_STT, 7) },
        },
    },

    {
        .name = "R0",
        .o = RB(R_GPQRST_O, 8), .oe = RB(R_GPQRST_OE, 8),
        .i = RB(R_GPQRST_I, 8), .ie = RB(R_GPQRST_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPQRST_PU, 8), .pd = RB(R_GPQRST_PD, 8),
        .func = { RB(R_FUNC1_QRST_EN, 8), RB(R_FUNC2_QRST_EN, 8),
                  RB(NO_REG, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 16), RB(R_GPQR_INTR0_CLR, 16),
                    RB(R_GPQR_INTR0_RAW, 16), RB(R_GPQR_INTR0_STT, 16) },
            [1] = { RB(R_GPQR_INTR1_MSK, 16), RB(R_GPQR_INTR1_CLR, 16),
                    RB(R_GPQR_INTR1_RAW, 16), RB(R_GPQR_INTR1_STT, 16) },
        },
    },

    {
        .name = "R1",
        .o = RB(R_GPQRST_O, 9), .oe = RB(R_GPQRST_OE, 9),
        .i = RB(R_GPQRST_I, 9), .ie = RB(R_GPQRST_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPQRST_PU, 9), .pd = RB(R_GPQRST_PD, 9),
        .func = { RB(R_FUNC1_QRST_EN, 9), RB(R_FUNC2_QRST_EN, 9),
                  RB(NO_REG, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 17), RB(R_GPQR_INTR0_CLR, 17),
                    RB(R_GPQR_INTR0_RAW, 17), RB(R_GPQR_INTR0_STT, 17) },
            [1] = { RB(R_GPQR_INTR1_MSK, 17), RB(R_GPQR_INTR1_CLR, 17),
                    RB(R_GPQR_INTR1_RAW, 17), RB(R_GPQR_INTR1_STT, 17) },
        },
    },

    {
        .name = "R2",
        .o = RB(R_GPQRST_O, 10), .oe = RB(R_GPQRST_OE, 10),
        .i = RB(R_GPQRST_I, 10), .ie = RB(R_GPQRST_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPQRST_PU, 10), .pd = RB(R_GPQRST_PD, 10),
        .func = { RB(R_FUNC1_QRST_EN, 10), RB(R_FUNC2_QRST_EN, 10),
                  RB(NO_REG, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 18), RB(R_GPQR_INTR0_CLR, 18),
                    RB(R_GPQR_INTR0_RAW, 18), RB(R_GPQR_INTR0_STT, 18) },
            [1] = { RB(R_GPQR_INTR1_MSK, 18), RB(R_GPQR_INTR1_CLR, 18),
                    RB(R_GPQR_INTR1_RAW, 18), RB(R_GPQR_INTR1_STT, 18) },
        },
    },

    {
        .name = "R3",
        .o = RB(R_GPQRST_O, 11), .oe = RB(R_GPQRST_OE, 11),
        .i = RB(R_GPQRST_I, 11), .ie = RB(R_GPQRST_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPQRST_PU, 11), .pd = RB(R_GPQRST_PD, 11),
        .func = { RB(R_FUNC1_QRST_EN, 11), RB(R_FUNC2_QRST_EN, 11),
                  RB(NO_REG, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 19), RB(R_GPQR_INTR0_CLR, 19),
                    RB(R_GPQR_INTR0_RAW, 19), RB(R_GPQR_INTR0_STT, 19) },
            [1] = { RB(R_GPQR_INTR1_MSK, 19), RB(R_GPQR_INTR1_CLR, 19),
                    RB(R_GPQR_INTR1_RAW, 19), RB(R_GPQR_INTR1_STT, 19) },
        },
    },

    {
        .name = "R4",
        .o = RB(R_GPQRST_O, 12), .oe = RB(R_GPQRST_OE, 12),
        .i = RB(R_GPQRST_I, 12), .ie = RB(R_GPQRST_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPQRST_PU, 12), .pd = RB(R_GPQRST_PD, 12),
        .func = { RB(R_FUNC1_QRST_EN, 12), RB(R_FUNC2_QRST_EN, 12),
                  RB(NO_REG, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 20), RB(R_GPQR_INTR0_CLR, 20),
                    RB(R_GPQR_INTR0_RAW, 20), RB(R_GPQR_INTR0_STT, 20) },
            [1] = { RB(R_GPQR_INTR1_MSK, 20), RB(R_GPQR_INTR1_CLR, 20),
                    RB(R_GPQR_INTR1_RAW, 20), RB(R_GPQR_INTR1_STT, 20) },
        },
    },

    {
        .name = "R5",
        .o = RB(R_GPQRST_O, 13), .oe = RB(R_GPQRST_OE, 13),
        .i = RB(R_GPQRST_I, 13), .ie = RB(R_GPQRST_IE, 13),
        .ode = RB(NO_REG, 13),
        .pu = RB(R_GPQRST_PU, 13), .pd = RB(R_GPQRST_PD, 13),
        .func = { RB(R_FUNC1_QRST_EN, 13), RB(R_FUNC2_QRST_EN, 13),
                  RB(NO_REG, 13), RB(NO_REG, 13),
                  RB(NO_REG, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 21), RB(R_GPQR_INTR0_CLR, 21),
                    RB(R_GPQR_INTR0_RAW, 21), RB(R_GPQR_INTR0_STT, 21) },
            [1] = { RB(R_GPQR_INTR1_MSK, 21), RB(R_GPQR_INTR1_CLR, 21),
                    RB(R_GPQR_INTR1_RAW, 21), RB(R_GPQR_INTR1_STT, 21) },
        },
    },

    {
        .name = "R6",
        .o = RB(R_GPQRST_O, 14), .oe = RB(R_GPQRST_OE, 14),
        .i = RB(R_GPQRST_I, 14), .ie = RB(R_GPQRST_IE, 14),
        .ode = RB(NO_REG, 14),
        .pu = RB(R_GPQRST_PU, 14), .pd = RB(R_GPQRST_PD, 14),
        .func = { RB(R_FUNC1_QRST_EN, 14), RB(R_FUNC2_QRST_EN, 14),
                  RB(NO_REG, 14), RB(NO_REG, 14),
                  RB(NO_REG, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 22), RB(R_GPQR_INTR0_CLR, 22),
                    RB(R_GPQR_INTR0_RAW, 22), RB(R_GPQR_INTR0_STT, 22) },
            [1] = { RB(R_GPQR_INTR1_MSK, 22), RB(R_GPQR_INTR1_CLR, 22),
                    RB(R_GPQR_INTR1_RAW, 22), RB(R_GPQR_INTR1_STT, 22) },
        },
    },

    {
        .name = "R7",
        .o = RB(R_GPQRST_O, 15), .oe = RB(R_GPQRST_OE, 15),
        .i = RB(R_GPQRST_I, 15), .ie = RB(R_GPQRST_IE, 15),
        .ode = RB(NO_REG, 15),
        .pu = RB(R_GPQRST_PU, 15), .pd = RB(R_GPQRST_PD, 15),
        .func = { RB(R_FUNC1_QRST_EN, 15), RB(R_FUNC2_QRST_EN, 15),
                  RB(NO_REG, 15), RB(NO_REG, 15),
                  RB(NO_REG, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPQR_INTR0_MSK, 23), RB(R_GPQR_INTR0_CLR, 23),
                    RB(R_GPQR_INTR0_RAW, 23), RB(R_GPQR_INTR0_STT, 23) },
            [1] = { RB(R_GPQR_INTR1_MSK, 23), RB(R_GPQR_INTR1_CLR, 23),
                    RB(R_GPQR_INTR1_RAW, 23), RB(R_GPQR_INTR1_STT, 23) },
        },
    },

    {
        .name = "S0",
        .o = RB(R_GPQRST_O, 16), .oe = RB(R_GPQRST_OE, 16),
        .i = RB(R_GPQRST_I, 16), .ie = RB(R_GPQRST_IE, 16),
        .ode = RB(NO_REG, 16),
        .pu = RB(R_GPQRST_PU, 16), .pd = RB(R_GPQRST_PD, 16),
        .func = { RB(R_FUNC1_QRST_EN, 16), RB(R_FUNC2_QRST_EN, 16),
                  RB(NO_REG, 16), RB(NO_REG, 16),
                  RB(NO_REG, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 0), RB(R_GPST_INTR0_CLR, 0),
                    RB(R_GPST_INTR0_RAW, 0), RB(R_GPST_INTR0_STT, 0) },
            [1] = { RB(R_GPST_INTR1_MSK, 0), RB(R_GPST_INTR1_CLR, 0),
                    RB(R_GPST_INTR1_RAW, 0), RB(R_GPST_INTR1_STT, 0) },
        },
    },

    {
        .name = "S1",
        .o = RB(R_GPQRST_O, 17), .oe = RB(R_GPQRST_OE, 17),
        .i = RB(R_GPQRST_I, 17), .ie = RB(R_GPQRST_IE, 17),
        .ode = RB(NO_REG, 17),
        .pu = RB(R_GPQRST_PU, 17), .pd = RB(R_GPQRST_PD, 17),
        .func = { RB(R_FUNC1_QRST_EN, 17), RB(R_FUNC2_QRST_EN, 17),
                  RB(NO_REG, 17), RB(NO_REG, 17),
                  RB(NO_REG, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 1), RB(R_GPST_INTR0_CLR, 1),
                    RB(R_GPST_INTR0_RAW, 1), RB(R_GPST_INTR0_STT, 1) },
            [1] = { RB(R_GPST_INTR1_MSK, 1), RB(R_GPST_INTR1_CLR, 1),
                    RB(R_GPST_INTR1_RAW, 1), RB(R_GPST_INTR1_STT, 1) },
        },
    },

    {
        .name = "S2",
        .o = RB(R_GPQRST_O, 18), .oe = RB(R_GPQRST_OE, 18),
        .i = RB(R_GPQRST_I, 18), .ie = RB(R_GPQRST_IE, 18),
        .ode = RB(NO_REG, 18),
        .pu = RB(R_GPQRST_PU, 18), .pd = RB(R_GPQRST_PD, 18),
        .func = { RB(R_FUNC1_QRST_EN, 18), RB(R_FUNC2_QRST_EN, 18),
                  RB(NO_REG, 18), RB(NO_REG, 18),
                  RB(NO_REG, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 2), RB(R_GPST_INTR0_CLR, 2),
                    RB(R_GPST_INTR0_RAW, 2), RB(R_GPST_INTR0_STT, 2) },
            [1] = { RB(R_GPST_INTR1_MSK, 2), RB(R_GPST_INTR1_CLR, 2),
                    RB(R_GPST_INTR1_RAW, 2), RB(R_GPST_INTR1_STT, 2) },
        },
    },

    {
        .name = "S3",
        .o = RB(R_GPQRST_O, 19), .oe = RB(R_GPQRST_OE, 19),
        .i = RB(R_GPQRST_I, 19), .ie = RB(R_GPQRST_IE, 19),
        .ode = RB(NO_REG, 19),
        .pu = RB(R_GPQRST_PU, 19), .pd = RB(R_GPQRST_PD, 19),
        .func = { RB(R_FUNC1_QRST_EN, 19), RB(R_FUNC2_QRST_EN, 19),
                  RB(NO_REG, 19), RB(NO_REG, 19),
                  RB(NO_REG, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 3), RB(R_GPST_INTR0_CLR, 3),
                    RB(R_GPST_INTR0_RAW, 3), RB(R_GPST_INTR0_STT, 3) },
            [1] = { RB(R_GPST_INTR1_MSK, 3), RB(R_GPST_INTR1_CLR, 3),
                    RB(R_GPST_INTR1_RAW, 3), RB(R_GPST_INTR1_STT, 3) },
        },
    },

    {
        .name = "S4",
        .o = RB(R_GPQRST_O, 20), .oe = RB(R_GPQRST_OE, 20),
        .i = RB(R_GPQRST_I, 20), .ie = RB(R_GPQRST_IE, 20),
        .ode = RB(NO_REG, 20),
        .pu = RB(R_GPQRST_PU, 20), .pd = RB(R_GPQRST_PD, 20),
        .func = { RB(R_FUNC1_QRST_EN, 20), RB(R_FUNC2_QRST_EN, 20),
                  RB(NO_REG, 20), RB(NO_REG, 20),
                  RB(NO_REG, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 4), RB(R_GPST_INTR0_CLR, 4),
                    RB(R_GPST_INTR0_RAW, 4), RB(R_GPST_INTR0_STT, 4) },
            [1] = { RB(R_GPST_INTR1_MSK, 4), RB(R_GPST_INTR1_CLR, 4),
                    RB(R_GPST_INTR1_RAW, 4), RB(R_GPST_INTR1_STT, 4) },
        },
    },

    {
        .name = "S5",
        .o = RB(R_GPQRST_O, 21), .oe = RB(R_GPQRST_OE, 21),
        .i = RB(R_GPQRST_I, 21), .ie = RB(R_GPQRST_IE, 21),
        .ode = RB(NO_REG, 21),
        .pu = RB(R_GPQRST_PU, 21), .pd = RB(R_GPQRST_PD, 21),
        .func = { RB(R_FUNC1_QRST_EN, 21), RB(R_FUNC2_QRST_EN, 21),
                  RB(NO_REG, 21), RB(NO_REG, 21),
                  RB(NO_REG, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 5), RB(R_GPST_INTR0_CLR, 5),
                    RB(R_GPST_INTR0_RAW, 5), RB(R_GPST_INTR0_STT, 5) },
            [1] = { RB(R_GPST_INTR1_MSK, 5), RB(R_GPST_INTR1_CLR, 5),
                    RB(R_GPST_INTR1_RAW, 5), RB(R_GPST_INTR1_STT, 5) },
        },
    },

    {
        .name = "S6",
        .o = RB(R_GPQRST_O, 22), .oe = RB(R_GPQRST_OE, 22),
        .i = RB(R_GPQRST_I, 22), .ie = RB(R_GPQRST_IE, 22),
        .ode = RB(NO_REG, 22),
        .pu = RB(R_GPQRST_PU, 22), .pd = RB(R_GPQRST_PD, 22),
        .func = { RB(R_FUNC1_QRST_EN, 22), RB(R_FUNC2_QRST_EN, 22),
                  RB(NO_REG, 22), RB(NO_REG, 22),
                  RB(NO_REG, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 6), RB(R_GPST_INTR0_CLR, 6),
                    RB(R_GPST_INTR0_RAW, 6), RB(R_GPST_INTR0_STT, 6) },
            [1] = { RB(R_GPST_INTR1_MSK, 6), RB(R_GPST_INTR1_CLR, 6),
                    RB(R_GPST_INTR1_RAW, 6), RB(R_GPST_INTR1_STT, 6) },
        },
    },

    {
        .name = "S7",
        .o = RB(R_GPQRST_O, 23), .oe = RB(R_GPQRST_OE, 23),
        .i = RB(R_GPQRST_I, 23), .ie = RB(R_GPQRST_IE, 23),
        .ode = RB(NO_REG, 23),
        .pu = RB(R_GPQRST_PU, 23), .pd = RB(R_GPQRST_PD, 23),
        .func = { RB(R_FUNC1_QRST_EN, 23), RB(R_FUNC2_QRST_EN, 23),
                  RB(NO_REG, 23), RB(NO_REG, 23),
                  RB(NO_REG, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 7), RB(R_GPST_INTR0_CLR, 7),
                    RB(R_GPST_INTR0_RAW, 7), RB(R_GPST_INTR0_STT, 7) },
            [1] = { RB(R_GPST_INTR1_MSK, 7), RB(R_GPST_INTR1_CLR, 7),
                    RB(R_GPST_INTR1_RAW, 7), RB(R_GPST_INTR1_STT, 7) },
        },
    },

    {
        .name = "T0",
        .o = RB(R_GPQRST_O, 24), .oe = RB(R_GPQRST_OE, 24),
        .i = RB(R_GPQRST_I, 24), .ie = RB(R_GPQRST_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPQRST_PU, 24), .pd = RB(R_GPQRST_PD, 24),
        .func = { RB(R_FUNC1_QRST_EN, 24), RB(R_FUNC2_QRST_EN, 24),
                  RB(NO_REG, 24), RB(R_FUNC4_QRST_EN, 24),
                  RB(NO_REG, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 16), RB(R_GPST_INTR0_CLR, 16),
                    RB(R_GPST_INTR0_RAW, 16), RB(R_GPST_INTR0_STT, 16) },
            [1] = { RB(R_GPST_INTR1_MSK, 16), RB(R_GPST_INTR1_CLR, 16),
                    RB(R_GPST_INTR1_RAW, 16), RB(R_GPST_INTR1_STT, 16) },
        },
    },

    {
        .name = "T1",
        .o = RB(R_GPQRST_O, 25), .oe = RB(R_GPQRST_OE, 25),
        .i = RB(R_GPQRST_I, 25), .ie = RB(R_GPQRST_IE, 25),
        .ode = RB(NO_REG, 25),
        .pu = RB(R_GPQRST_PU, 25), .pd = RB(R_GPQRST_PD, 25),
        .func = { RB(R_FUNC1_QRST_EN, 25), RB(R_FUNC2_QRST_EN, 25),
                  RB(NO_REG, 25), RB(R_FUNC4_QRST_EN, 25),
                  RB(NO_REG, 25) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 17), RB(R_GPST_INTR0_CLR, 17),
                    RB(R_GPST_INTR0_RAW, 17), RB(R_GPST_INTR0_STT, 17) },
            [1] = { RB(R_GPST_INTR1_MSK, 17), RB(R_GPST_INTR1_CLR, 17),
                    RB(R_GPST_INTR1_RAW, 17), RB(R_GPST_INTR1_STT, 17) },
        },
    },

    {
        .name = "T2",
        .o = RB(R_GPQRST_O, 26), .oe = RB(R_GPQRST_OE, 26),
        .i = RB(R_GPQRST_I, 26), .ie = RB(R_GPQRST_IE, 26),
        .ode = RB(NO_REG, 26),
        .pu = RB(R_GPQRST_PU, 26), .pd = RB(R_GPQRST_PD, 26),
        .func = { RB(R_FUNC1_QRST_EN, 26), RB(R_FUNC2_QRST_EN, 26),
                  RB(NO_REG, 26), RB(R_FUNC4_QRST_EN, 26),
                  RB(NO_REG, 26) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 18), RB(R_GPST_INTR0_CLR, 18),
                    RB(R_GPST_INTR0_RAW, 18), RB(R_GPST_INTR0_STT, 18) },
            [1] = { RB(R_GPST_INTR1_MSK, 18), RB(R_GPST_INTR1_CLR, 18),
                    RB(R_GPST_INTR1_RAW, 18), RB(R_GPST_INTR1_STT, 18) },
        },
    },

    {
        .name = "T3",
        .o = RB(R_GPQRST_O, 27), .oe = RB(R_GPQRST_OE, 27),
        .i = RB(R_GPQRST_I, 27), .ie = RB(R_GPQRST_IE, 27),
        .ode = RB(NO_REG, 27),
        .pu = RB(R_GPQRST_PU, 27), .pd = RB(R_GPQRST_PD, 27),
        .func = { RB(R_FUNC1_QRST_EN, 27), RB(R_FUNC2_QRST_EN, 27),
                  RB(NO_REG, 27), RB(R_FUNC4_QRST_EN, 27),
                  RB(NO_REG, 27) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 19), RB(R_GPST_INTR0_CLR, 19),
                    RB(R_GPST_INTR0_RAW, 19), RB(R_GPST_INTR0_STT, 19) },
            [1] = { RB(R_GPST_INTR1_MSK, 19), RB(R_GPST_INTR1_CLR, 19),
                    RB(R_GPST_INTR1_RAW, 19), RB(R_GPST_INTR1_STT, 19) },
        },
    },

    {
        .name = "T4",
        .o = RB(R_GPQRST_O, 28), .oe = RB(R_GPQRST_OE, 28),
        .i = RB(R_GPQRST_I, 28), .ie = RB(R_GPQRST_IE, 28),
        .ode = RB(NO_REG, 28),
        .pu = RB(R_GPQRST_PU, 28), .pd = RB(R_GPQRST_PD, 28),
        .func = { RB(R_FUNC1_QRST_EN, 28), RB(R_FUNC2_QRST_EN, 28),
                  RB(NO_REG, 28), RB(R_FUNC4_QRST_EN, 28),
                  RB(NO_REG, 28) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 20), RB(R_GPST_INTR0_CLR, 20),
                    RB(R_GPST_INTR0_RAW, 20), RB(R_GPST_INTR0_STT, 20) },
            [1] = { RB(R_GPST_INTR1_MSK, 20), RB(R_GPST_INTR1_CLR, 20),
                    RB(R_GPST_INTR1_RAW, 20), RB(R_GPST_INTR1_STT, 20) },
        },
    },

    {
        .name = "T5",
        .o = RB(R_GPQRST_O, 29), .oe = RB(R_GPQRST_OE, 29),
        .i = RB(R_GPQRST_I, 29), .ie = RB(R_GPQRST_IE, 29),
        .ode = RB(NO_REG, 29),
        .pu = RB(R_GPQRST_PU, 29), .pd = RB(R_GPQRST_PD, 29),
        .func = { RB(R_FUNC1_QRST_EN, 29), RB(R_FUNC2_QRST_EN, 29),
                  RB(NO_REG, 29), RB(R_FUNC4_QRST_EN, 29),
                  RB(NO_REG, 29) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 21), RB(R_GPST_INTR0_CLR, 21),
                    RB(R_GPST_INTR0_RAW, 21), RB(R_GPST_INTR0_STT, 21) },
            [1] = { RB(R_GPST_INTR1_MSK, 21), RB(R_GPST_INTR1_CLR, 21),
                    RB(R_GPST_INTR1_RAW, 21), RB(R_GPST_INTR1_STT, 21) },
        },
    },

    {
        .name = "T6",
        .o = RB(R_GPQRST_O, 30), .oe = RB(R_GPQRST_OE, 30),
        .i = RB(R_GPQRST_I, 30), .ie = RB(R_GPQRST_IE, 30),
        .ode = RB(NO_REG, 30),
        .pu = RB(R_GPQRST_PU, 30), .pd = RB(R_GPQRST_PD, 30),
        .func = { RB(R_FUNC1_QRST_EN, 30), RB(R_FUNC2_QRST_EN, 30),
                  RB(NO_REG, 30), RB(R_FUNC4_QRST_EN, 30),
                  RB(NO_REG, 30) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 22), RB(R_GPST_INTR0_CLR, 22),
                    RB(R_GPST_INTR0_RAW, 22), RB(R_GPST_INTR0_STT, 22) },
            [1] = { RB(R_GPST_INTR1_MSK, 22), RB(R_GPST_INTR1_CLR, 22),
                    RB(R_GPST_INTR1_RAW, 22), RB(R_GPST_INTR1_STT, 22) },
        },
    },

    {
        .name = "T7",
        .o = RB(R_GPQRST_O, 31), .oe = RB(R_GPQRST_OE, 31),
        .i = RB(R_GPQRST_I, 31), .ie = RB(R_GPQRST_IE, 31),
        .ode = RB(NO_REG, 31),
        .pu = RB(R_GPQRST_PU, 31), .pd = RB(R_GPQRST_PD, 31),
        .func = { RB(R_FUNC1_QRST_EN, 31), RB(R_FUNC2_QRST_EN, 31),
                  RB(NO_REG, 31), RB(R_FUNC4_QRST_EN, 31),
                  RB(NO_REG, 31) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPST_INTR0_MSK, 23), RB(R_GPST_INTR0_CLR, 23),
                    RB(R_GPST_INTR0_RAW, 23), RB(R_GPST_INTR0_STT, 23) },
            [1] = { RB(R_GPST_INTR1_MSK, 23), RB(R_GPST_INTR1_CLR, 23),
                    RB(R_GPST_INTR1_RAW, 23), RB(R_GPST_INTR1_STT, 23) },
        },
    },

    {
        .name = "U0",
        .o = RB(R_GPUVWX_O, 0), .oe = RB(R_GPUVWX_OE, 0),
        .i = RB(R_GPUVWX_I, 0), .ie = RB(R_GPUVWX_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPUVWX_PU, 0), .pd = RB(R_GPUVWX_PD, 0),
        .func = { RB(R_FUNC1_UVWX_EN, 0), RB(NO_REG, 0),
                  RB(NO_REG, 0), RB(R_FUNC4_UVWX_EN, 0),
                  RB(NO_REG, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 0), RB(R_GPUV_INTR0_CLR, 0),
                    RB(R_GPUV_INTR0_RAW, 0), RB(R_GPUV_INTR0_STT, 0) },
            [1] = { RB(R_GPUV_INTR1_MSK, 0), RB(R_GPUV_INTR1_CLR, 0),
                    RB(R_GPUV_INTR1_RAW, 0), RB(R_GPUV_INTR1_STT, 0) },
        },
    },

    {
        .name = "U1",
        .o = RB(R_GPUVWX_O, 1), .oe = RB(R_GPUVWX_OE, 1),
        .i = RB(R_GPUVWX_I, 1), .ie = RB(R_GPUVWX_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPUVWX_PU, 1), .pd = RB(R_GPUVWX_PD, 1),
        .func = { RB(R_FUNC1_UVWX_EN, 1), RB(NO_REG, 1),
                  RB(NO_REG, 1), RB(R_FUNC4_UVWX_EN, 1),
                  RB(NO_REG, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 1), RB(R_GPUV_INTR0_CLR, 1),
                    RB(R_GPUV_INTR0_RAW, 1), RB(R_GPUV_INTR0_STT, 1) },
            [1] = { RB(R_GPUV_INTR1_MSK, 1), RB(R_GPUV_INTR1_CLR, 1),
                    RB(R_GPUV_INTR1_RAW, 1), RB(R_GPUV_INTR1_STT, 1) },
        },
    },

    {
        .name = "U2",
        .o = RB(R_GPUVWX_O, 2), .oe = RB(R_GPUVWX_OE, 2),
        .i = RB(R_GPUVWX_I, 2), .ie = RB(R_GPUVWX_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPUVWX_PU, 2), .pd = RB(R_GPUVWX_PD, 2),
        .func = { RB(R_FUNC1_UVWX_EN, 2), RB(NO_REG, 2),
                  RB(NO_REG, 2), RB(R_FUNC4_UVWX_EN, 2),
                  RB(NO_REG, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 2), RB(R_GPUV_INTR0_CLR, 2),
                    RB(R_GPUV_INTR0_RAW, 2), RB(R_GPUV_INTR0_STT, 2) },
            [1] = { RB(R_GPUV_INTR1_MSK, 2), RB(R_GPUV_INTR1_CLR, 2),
                    RB(R_GPUV_INTR1_RAW, 2), RB(R_GPUV_INTR1_STT, 2) },
        },
    },

    {
        .name = "U3",
        .o = RB(R_GPUVWX_O, 3), .oe = RB(R_GPUVWX_OE, 3),
        .i = RB(R_GPUVWX_I, 3), .ie = RB(R_GPUVWX_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPUVWX_PU, 3), .pd = RB(R_GPUVWX_PD, 3),
        .func = { RB(R_FUNC1_UVWX_EN, 3), RB(NO_REG, 3),
                  RB(NO_REG, 3), RB(R_FUNC4_UVWX_EN, 3),
                  RB(NO_REG, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 3), RB(R_GPUV_INTR0_CLR, 3),
                    RB(R_GPUV_INTR0_RAW, 3), RB(R_GPUV_INTR0_STT, 3) },
            [1] = { RB(R_GPUV_INTR1_MSK, 3), RB(R_GPUV_INTR1_CLR, 3),
                    RB(R_GPUV_INTR1_RAW, 3), RB(R_GPUV_INTR1_STT, 3) },
        },
    },

    {
        .name = "U4",
        .o = RB(R_GPUVWX_O, 4), .oe = RB(R_GPUVWX_OE, 4),
        .i = RB(R_GPUVWX_I, 4), .ie = RB(R_GPUVWX_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPUVWX_PU, 4), .pd = RB(R_GPUVWX_PD, 4),
        .func = { RB(R_FUNC1_UVWX_EN, 4), RB(NO_REG, 4),
                  RB(NO_REG, 4), RB(R_FUNC4_UVWX_EN, 4),
                  RB(NO_REG, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 4), RB(R_GPUV_INTR0_CLR, 4),
                    RB(R_GPUV_INTR0_RAW, 4), RB(R_GPUV_INTR0_STT, 4) },
            [1] = { RB(R_GPUV_INTR1_MSK, 4), RB(R_GPUV_INTR1_CLR, 4),
                    RB(R_GPUV_INTR1_RAW, 4), RB(R_GPUV_INTR1_STT, 4) },
        },
    },

    {
        .name = "U5",
        .o = RB(R_GPUVWX_O, 5), .oe = RB(R_GPUVWX_OE, 5),
        .i = RB(R_GPUVWX_I, 5), .ie = RB(R_GPUVWX_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPUVWX_PU, 5), .pd = RB(R_GPUVWX_PD, 5),
        .func = { RB(R_FUNC1_UVWX_EN, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5), RB(R_FUNC4_UVWX_EN, 5),
                  RB(NO_REG, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 5), RB(R_GPUV_INTR0_CLR, 5),
                    RB(R_GPUV_INTR0_RAW, 5), RB(R_GPUV_INTR0_STT, 5) },
            [1] = { RB(R_GPUV_INTR1_MSK, 5), RB(R_GPUV_INTR1_CLR, 5),
                    RB(R_GPUV_INTR1_RAW, 5), RB(R_GPUV_INTR1_STT, 5) },
        },
    },

    {
        .name = "U6",
        .o = RB(R_GPUVWX_O, 6), .oe = RB(R_GPUVWX_OE, 6),
        .i = RB(R_GPUVWX_I, 6), .ie = RB(R_GPUVWX_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPUVWX_PU, 6), .pd = RB(R_GPUVWX_PD, 6),
        .func = { RB(R_FUNC1_UVWX_EN, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6), RB(R_FUNC4_UVWX_EN, 6),
                  RB(NO_REG, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 6), RB(R_GPUV_INTR0_CLR, 6),
                    RB(R_GPUV_INTR0_RAW, 6), RB(R_GPUV_INTR0_STT, 6) },
            [1] = { RB(R_GPUV_INTR1_MSK, 6), RB(R_GPUV_INTR1_CLR, 6),
                    RB(R_GPUV_INTR1_RAW, 6), RB(R_GPUV_INTR1_STT, 6) },
        },
    },

    {
        .name = "U7",
        .o = RB(R_GPUVWX_O, 7), .oe = RB(R_GPUVWX_OE, 7),
        .i = RB(R_GPUVWX_I, 7), .ie = RB(R_GPUVWX_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPUVWX_PU, 7), .pd = RB(R_GPUVWX_PD, 7),
        .func = { RB(R_FUNC1_UVWX_EN, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7), RB(R_FUNC4_UVWX_EN, 7),
                  RB(NO_REG, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 7), RB(R_GPUV_INTR0_CLR, 7),
                    RB(R_GPUV_INTR0_RAW, 7), RB(R_GPUV_INTR0_STT, 7) },
            [1] = { RB(R_GPUV_INTR1_MSK, 7), RB(R_GPUV_INTR1_CLR, 7),
                    RB(R_GPUV_INTR1_RAW, 7), RB(R_GPUV_INTR1_STT, 7) },
        },
    },

    {
        .name = "V0",
        .o = RB(R_GPUVWX_O, 8), .oe = RB(R_GPUVWX_OE, 8),
        .i = RB(R_GPUVWX_I, 8), .ie = RB(R_GPUVWX_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPUVWX_PU, 8), .pd = RB(R_GPUVWX_PD, 8),
        .func = { RB(R_FUNC1_UVWX_EN, 8), RB(R_FUNC2_UVWX_EN, 8),
                  RB(NO_REG, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 16), RB(R_GPUV_INTR0_CLR, 16),
                    RB(R_GPUV_INTR0_RAW, 16), RB(R_GPUV_INTR0_STT, 16) },
            [1] = { RB(R_GPUV_INTR1_MSK, 16), RB(R_GPUV_INTR1_CLR, 16),
                    RB(R_GPUV_INTR1_RAW, 16), RB(R_GPUV_INTR1_STT, 16) },
        },
    },

    {
        .name = "V1",
        .o = RB(R_GPUVWX_O, 9), .oe = RB(R_GPUVWX_OE, 9),
        .i = RB(R_GPUVWX_I, 9), .ie = RB(R_GPUVWX_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPUVWX_PU, 9), .pd = RB(R_GPUVWX_PD, 9),
        .func = { RB(R_FUNC1_UVWX_EN, 9), RB(R_FUNC2_UVWX_EN, 9),
                  RB(NO_REG, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 17), RB(R_GPUV_INTR0_CLR, 17),
                    RB(R_GPUV_INTR0_RAW, 17), RB(R_GPUV_INTR0_STT, 17) },
            [1] = { RB(R_GPUV_INTR1_MSK, 17), RB(R_GPUV_INTR1_CLR, 17),
                    RB(R_GPUV_INTR1_RAW, 17), RB(R_GPUV_INTR1_STT, 17) },
        },
    },

    {
        .name = "V2",
        .o = RB(R_GPUVWX_O, 10), .oe = RB(R_GPUVWX_OE, 10),
        .i = RB(R_GPUVWX_I, 10), .ie = RB(R_GPUVWX_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPUVWX_PU, 10), .pd = RB(R_GPUVWX_PD, 10),
        .func = { RB(R_FUNC1_UVWX_EN, 10), RB(R_FUNC2_UVWX_EN, 10),
                  RB(NO_REG, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 18), RB(R_GPUV_INTR0_CLR, 18),
                    RB(R_GPUV_INTR0_RAW, 18), RB(R_GPUV_INTR0_STT, 18) },
            [1] = { RB(R_GPUV_INTR1_MSK, 18), RB(R_GPUV_INTR1_CLR, 18),
                    RB(R_GPUV_INTR1_RAW, 18), RB(R_GPUV_INTR1_STT, 18) },
        },
    },

    {
        .name = "V3",
        .o = RB(R_GPUVWX_O, 11), .oe = RB(R_GPUVWX_OE, 11),
        .i = RB(R_GPUVWX_I, 11), .ie = RB(R_GPUVWX_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPUVWX_PU, 11), .pd = RB(R_GPUVWX_PD, 11),
        .func = { RB(R_FUNC1_UVWX_EN, 11), RB(R_FUNC2_UVWX_EN, 11),
                  RB(NO_REG, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 19), RB(R_GPUV_INTR0_CLR, 19),
                    RB(R_GPUV_INTR0_RAW, 19), RB(R_GPUV_INTR0_STT, 19) },
            [1] = { RB(R_GPUV_INTR1_MSK, 19), RB(R_GPUV_INTR1_CLR, 19),
                    RB(R_GPUV_INTR1_RAW, 19), RB(R_GPUV_INTR1_STT, 19) },
        },
    },

    {
        .name = "V4",
        .o = RB(R_GPUVWX_O, 12), .oe = RB(R_GPUVWX_OE, 12),
        .i = RB(R_GPUVWX_I, 12), .ie = RB(R_GPUVWX_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPUVWX_PU, 12), .pd = RB(R_GPUVWX_PD, 12),
        .func = { RB(R_FUNC1_UVWX_EN, 12), RB(R_FUNC2_UVWX_EN, 12),
                  RB(NO_REG, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 20), RB(R_GPUV_INTR0_CLR, 20),
                    RB(R_GPUV_INTR0_RAW, 20), RB(R_GPUV_INTR0_STT, 20) },
            [1] = { RB(R_GPUV_INTR1_MSK, 20), RB(R_GPUV_INTR1_CLR, 20),
                    RB(R_GPUV_INTR1_RAW, 20), RB(R_GPUV_INTR1_STT, 20) },
        },
    },

    {
        .name = "V5",
        .o = RB(R_GPUVWX_O, 13), .oe = RB(R_GPUVWX_OE, 13),
        .i = RB(R_GPUVWX_I, 13), .ie = RB(R_GPUVWX_IE, 13),
        .ode = RB(NO_REG, 13),
        .pu = RB(R_GPUVWX_PU, 13), .pd = RB(R_GPUVWX_PD, 13),
        .func = { RB(R_FUNC1_UVWX_EN, 13), RB(R_FUNC2_UVWX_EN, 13),
                  RB(NO_REG, 13), RB(NO_REG, 13),
                  RB(NO_REG, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 21), RB(R_GPUV_INTR0_CLR, 21),
                    RB(R_GPUV_INTR0_RAW, 21), RB(R_GPUV_INTR0_STT, 21) },
            [1] = { RB(R_GPUV_INTR1_MSK, 21), RB(R_GPUV_INTR1_CLR, 21),
                    RB(R_GPUV_INTR1_RAW, 21), RB(R_GPUV_INTR1_STT, 21) },
        },
    },

    {
        .name = "V6",
        .o = RB(R_GPUVWX_O, 14), .oe = RB(R_GPUVWX_OE, 14),
        .i = RB(R_GPUVWX_I, 14), .ie = RB(R_GPUVWX_IE, 14),
        .ode = RB(NO_REG, 14),
        .pu = RB(R_GPUVWX_PU, 14), .pd = RB(R_GPUVWX_PD, 14),
        .func = { RB(R_FUNC1_UVWX_EN, 14), RB(R_FUNC2_UVWX_EN, 14),
                  RB(NO_REG, 14), RB(NO_REG, 14),
                  RB(NO_REG, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 22), RB(R_GPUV_INTR0_CLR, 22),
                    RB(R_GPUV_INTR0_RAW, 22), RB(R_GPUV_INTR0_STT, 22) },
            [1] = { RB(R_GPUV_INTR1_MSK, 22), RB(R_GPUV_INTR1_CLR, 22),
                    RB(R_GPUV_INTR1_RAW, 22), RB(R_GPUV_INTR1_STT, 22) },
        },
    },

    {
        .name = "V7",
        .o = RB(R_GPUVWX_O, 15), .oe = RB(R_GPUVWX_OE, 15),
        .i = RB(R_GPUVWX_I, 15), .ie = RB(R_GPUVWX_IE, 15),
        .ode = RB(NO_REG, 15),
        .pu = RB(R_GPUVWX_PU, 15), .pd = RB(R_GPUVWX_PD, 15),
        .func = { RB(R_FUNC1_UVWX_EN, 15), RB(R_FUNC2_UVWX_EN, 15),
                  RB(NO_REG, 15), RB(NO_REG, 15),
                  RB(NO_REG, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPUV_INTR0_MSK, 23), RB(R_GPUV_INTR0_CLR, 23),
                    RB(R_GPUV_INTR0_RAW, 23), RB(R_GPUV_INTR0_STT, 23) },
            [1] = { RB(R_GPUV_INTR1_MSK, 23), RB(R_GPUV_INTR1_CLR, 23),
                    RB(R_GPUV_INTR1_RAW, 23), RB(R_GPUV_INTR1_STT, 23) },
        },
    },

    {
        .name = "W0",
        .o = RB(R_GPUVWX_O, 16), .oe = RB(R_GPUVWX_OE, 16),
        .i = RB(R_GPUVWX_I, 16), .ie = RB(R_GPUVWX_IE, 16),
        .ode = RB(NO_REG, 16),
        .pu = RB(R_GPUVWX_PU, 16), .pd = RB(R_GPUVWX_PD, 16),
        .func = { RB(R_FUNC1_UVWX_EN, 16), RB(R_FUNC2_UVWX_EN, 16),
                  RB(R_FUNC3_UVWX_EN, 16), RB(NO_REG, 16),
                  RB(NO_REG, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 0), RB(R_GPWX_INTR0_CLR, 0),
                    RB(R_GPWX_INTR0_RAW, 0), RB(R_GPWX_INTR0_STT, 0) },
            [1] = { RB(R_GPWX_INTR1_MSK, 0), RB(R_GPWX_INTR1_CLR, 0),
                    RB(R_GPWX_INTR1_RAW, 0), RB(R_GPWX_INTR1_STT, 0) },
        },
    },

    {
        .name = "W1",
        .o = RB(R_GPUVWX_O, 17), .oe = RB(R_GPUVWX_OE, 17),
        .i = RB(R_GPUVWX_I, 17), .ie = RB(R_GPUVWX_IE, 17),
        .ode = RB(NO_REG, 17),
        .pu = RB(R_GPUVWX_PU, 17), .pd = RB(R_GPUVWX_PD, 17),
        .func = { RB(R_FUNC1_UVWX_EN, 17), RB(R_FUNC2_UVWX_EN, 17),
                  RB(R_FUNC3_UVWX_EN, 17), RB(NO_REG, 17),
                  RB(NO_REG, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 1), RB(R_GPWX_INTR0_CLR, 1),
                    RB(R_GPWX_INTR0_RAW, 1), RB(R_GPWX_INTR0_STT, 1) },
            [1] = { RB(R_GPWX_INTR1_MSK, 1), RB(R_GPWX_INTR1_CLR, 1),
                    RB(R_GPWX_INTR1_RAW, 1), RB(R_GPWX_INTR1_STT, 1) },
        },
    },

    {
        .name = "W2",
        .o = RB(R_GPUVWX_O, 18), .oe = RB(R_GPUVWX_OE, 18),
        .i = RB(R_GPUVWX_I, 18), .ie = RB(R_GPUVWX_IE, 18),
        .ode = RB(NO_REG, 18),
        .pu = RB(R_GPUVWX_PU, 18), .pd = RB(R_GPUVWX_PD, 18),
        .func = { RB(R_FUNC1_UVWX_EN, 18), RB(R_FUNC2_UVWX_EN, 18),
                  RB(R_FUNC3_UVWX_EN, 18), RB(NO_REG, 18),
                  RB(NO_REG, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 2), RB(R_GPWX_INTR0_CLR, 2),
                    RB(R_GPWX_INTR0_RAW, 2), RB(R_GPWX_INTR0_STT, 2) },
            [1] = { RB(R_GPWX_INTR1_MSK, 2), RB(R_GPWX_INTR1_CLR, 2),
                    RB(R_GPWX_INTR1_RAW, 2), RB(R_GPWX_INTR1_STT, 2) },
        },
    },

    {
        .name = "W3",
        .o = RB(R_GPUVWX_O, 19), .oe = RB(R_GPUVWX_OE, 19),
        .i = RB(R_GPUVWX_I, 19), .ie = RB(R_GPUVWX_IE, 19),
        .ode = RB(NO_REG, 19),
        .pu = RB(R_GPUVWX_PU, 19), .pd = RB(R_GPUVWX_PD, 19),
        .func = { RB(R_FUNC1_UVWX_EN, 19), RB(R_FUNC2_UVWX_EN, 19),
                  RB(R_FUNC3_UVWX_EN, 19), RB(NO_REG, 19),
                  RB(NO_REG, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 3), RB(R_GPWX_INTR0_CLR, 3),
                    RB(R_GPWX_INTR0_RAW, 3), RB(R_GPWX_INTR0_STT, 3) },
            [1] = { RB(R_GPWX_INTR1_MSK, 3), RB(R_GPWX_INTR1_CLR, 3),
                    RB(R_GPWX_INTR1_RAW, 3), RB(R_GPWX_INTR1_STT, 3) },
        },
    },

    {
        .name = "W4",
        .o = RB(R_GPUVWX_O, 20), .oe = RB(R_GPUVWX_OE, 20),
        .i = RB(R_GPUVWX_I, 20), .ie = RB(R_GPUVWX_IE, 20),
        .ode = RB(NO_REG, 20),
        .pu = RB(R_GPUVWX_PU, 20), .pd = RB(R_GPUVWX_PD, 20),
        .func = { RB(R_FUNC1_UVWX_EN, 20), RB(R_FUNC2_UVWX_EN, 20),
                  RB(R_FUNC3_UVWX_EN, 20), RB(NO_REG, 20),
                  RB(NO_REG, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 4), RB(R_GPWX_INTR0_CLR, 4),
                    RB(R_GPWX_INTR0_RAW, 4), RB(R_GPWX_INTR0_STT, 4) },
            [1] = { RB(R_GPWX_INTR1_MSK, 4), RB(R_GPWX_INTR1_CLR, 4),
                    RB(R_GPWX_INTR1_RAW, 4), RB(R_GPWX_INTR1_STT, 4) },
        },
    },

    {
        .name = "W5",
        .o = RB(R_GPUVWX_O, 21), .oe = RB(R_GPUVWX_OE, 21),
        .i = RB(R_GPUVWX_I, 21), .ie = RB(R_GPUVWX_IE, 21),
        .ode = RB(NO_REG, 21),
        .pu = RB(R_GPUVWX_PU, 21), .pd = RB(R_GPUVWX_PD, 21),
        .func = { RB(R_FUNC1_UVWX_EN, 21), RB(R_FUNC2_UVWX_EN, 21),
                  RB(R_FUNC3_UVWX_EN, 21), RB(NO_REG, 21),
                  RB(NO_REG, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 5), RB(R_GPWX_INTR0_CLR, 5),
                    RB(R_GPWX_INTR0_RAW, 5), RB(R_GPWX_INTR0_STT, 5) },
            [1] = { RB(R_GPWX_INTR1_MSK, 5), RB(R_GPWX_INTR1_CLR, 5),
                    RB(R_GPWX_INTR1_RAW, 5), RB(R_GPWX_INTR1_STT, 5) },
        },
    },

    {
        .name = "W6",
        .o = RB(R_GPUVWX_O, 22), .oe = RB(R_GPUVWX_OE, 22),
        .i = RB(R_GPUVWX_I, 22), .ie = RB(R_GPUVWX_IE, 22),
        .ode = RB(NO_REG, 22),
        .pu = RB(R_GPUVWX_PU, 22), .pd = RB(R_GPUVWX_PD, 22),
        .func = { RB(R_FUNC1_UVWX_EN, 22), RB(R_FUNC2_UVWX_EN, 22),
                  RB(R_FUNC3_UVWX_EN, 22), RB(NO_REG, 22),
                  RB(NO_REG, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 6), RB(R_GPWX_INTR0_CLR, 6),
                    RB(R_GPWX_INTR0_RAW, 6), RB(R_GPWX_INTR0_STT, 6) },
            [1] = { RB(R_GPWX_INTR1_MSK, 6), RB(R_GPWX_INTR1_CLR, 6),
                    RB(R_GPWX_INTR1_RAW, 6), RB(R_GPWX_INTR1_STT, 6) },
        },
    },

    {
        .name = "W7",
        .o = RB(R_GPUVWX_O, 23), .oe = RB(R_GPUVWX_OE, 23),
        .i = RB(R_GPUVWX_I, 23), .ie = RB(R_GPUVWX_IE, 23),
        .ode = RB(NO_REG, 23),
        .pu = RB(R_GPUVWX_PU, 23), .pd = RB(R_GPUVWX_PD, 23),
        .func = { RB(R_FUNC1_UVWX_EN, 23), RB(R_FUNC2_UVWX_EN, 23),
                  RB(R_FUNC3_UVWX_EN, 23), RB(NO_REG, 23),
                  RB(NO_REG, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 7), RB(R_GPWX_INTR0_CLR, 7),
                    RB(R_GPWX_INTR0_RAW, 7), RB(R_GPWX_INTR0_STT, 7) },
            [1] = { RB(R_GPWX_INTR1_MSK, 7), RB(R_GPWX_INTR1_CLR, 7),
                    RB(R_GPWX_INTR1_RAW, 7), RB(R_GPWX_INTR1_STT, 7) },
        },
    },

    {
        .name = "X0",
        .o = RB(R_GPUVWX_O, 24), .oe = RB(R_GPUVWX_OE, 24),
        .i = RB(R_GPUVWX_I, 24), .ie = RB(R_GPUVWX_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPUVWX_PU, 24), .pd = RB(R_GPUVWX_PD, 24),
        .func = { RB(R_FUNC1_UVWX_EN, 24), RB(R_FUNC2_UVWX_EN, 24),
                  RB(R_FUNC3_UVWX_EN, 24), RB(NO_REG, 24),
                  RB(NO_REG, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 16), RB(R_GPWX_INTR0_CLR, 16),
                    RB(R_GPWX_INTR0_RAW, 16), RB(R_GPWX_INTR0_STT, 16) },
            [1] = { RB(R_GPWX_INTR1_MSK, 16), RB(R_GPWX_INTR1_CLR, 16),
                    RB(R_GPWX_INTR1_RAW, 16), RB(R_GPWX_INTR1_STT, 16) },
        },
    },

    {
        .name = "X1",
        .o = RB(R_GPUVWX_O, 25), .oe = RB(R_GPUVWX_OE, 25),
        .i = RB(R_GPUVWX_I, 25), .ie = RB(R_GPUVWX_IE, 25),
        .ode = RB(NO_REG, 25),
        .pu = RB(R_GPUVWX_PU, 25), .pd = RB(R_GPUVWX_PD, 25),
        .func = { RB(R_FUNC1_UVWX_EN, 25), RB(R_FUNC2_UVWX_EN, 25),
                  RB(R_FUNC3_UVWX_EN, 25), RB(NO_REG, 25),
                  RB(NO_REG, 25) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 17), RB(R_GPWX_INTR0_CLR, 17),
                    RB(R_GPWX_INTR0_RAW, 17), RB(R_GPWX_INTR0_STT, 17) },
            [1] = { RB(R_GPWX_INTR1_MSK, 17), RB(R_GPWX_INTR1_CLR, 17),
                    RB(R_GPWX_INTR1_RAW, 17), RB(R_GPWX_INTR1_STT, 17) },
        },
    },

    {
        .name = "X2",
        .o = RB(R_GPUVWX_O, 26), .oe = RB(R_GPUVWX_OE, 26),
        .i = RB(R_GPUVWX_I, 26), .ie = RB(R_GPUVWX_IE, 26),
        .ode = RB(NO_REG, 26),
        .pu = RB(R_GPUVWX_PU, 26), .pd = RB(R_GPUVWX_PD, 26),
        .func = { RB(R_FUNC1_UVWX_EN, 26), RB(R_FUNC2_UVWX_EN, 26),
                  RB(R_FUNC3_UVWX_EN, 26), RB(NO_REG, 26),
                  RB(NO_REG, 26) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 18), RB(R_GPWX_INTR0_CLR, 18),
                    RB(R_GPWX_INTR0_RAW, 18), RB(R_GPWX_INTR0_STT, 18) },
            [1] = { RB(R_GPWX_INTR1_MSK, 18), RB(R_GPWX_INTR1_CLR, 18),
                    RB(R_GPWX_INTR1_RAW, 18), RB(R_GPWX_INTR1_STT, 18) },
        },
    },

    {
        .name = "X3",
        .o = RB(R_GPUVWX_O, 27), .oe = RB(R_GPUVWX_OE, 27),
        .i = RB(R_GPUVWX_I, 27), .ie = RB(R_GPUVWX_IE, 27),
        .ode = RB(NO_REG, 27),
        .pu = RB(R_GPUVWX_PU, 27), .pd = RB(R_GPUVWX_PD, 27),
        .func = { RB(R_FUNC1_UVWX_EN, 27), RB(R_FUNC2_UVWX_EN, 27),
                  RB(R_FUNC3_UVWX_EN, 27), RB(NO_REG, 27),
                  RB(NO_REG, 27) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 19), RB(R_GPWX_INTR0_CLR, 19),
                    RB(R_GPWX_INTR0_RAW, 19), RB(R_GPWX_INTR0_STT, 19) },
            [1] = { RB(R_GPWX_INTR1_MSK, 19), RB(R_GPWX_INTR1_CLR, 19),
                    RB(R_GPWX_INTR1_RAW, 19), RB(R_GPWX_INTR1_STT, 19) },
        },
    },

    {
        .name = "X4",
        .o = RB(R_GPUVWX_O, 28), .oe = RB(R_GPUVWX_OE, 28),
        .i = RB(R_GPUVWX_I, 28), .ie = RB(R_GPUVWX_IE, 28),
        .ode = RB(NO_REG, 28),
        .pu = RB(R_GPUVWX_PU, 28), .pd = RB(R_GPUVWX_PD, 28),
        .func = { RB(R_FUNC1_UVWX_EN, 28), RB(R_FUNC2_UVWX_EN, 28),
                  RB(R_FUNC3_UVWX_EN, 28), RB(NO_REG, 28),
                  RB(NO_REG, 28) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 20), RB(R_GPWX_INTR0_CLR, 20),
                    RB(R_GPWX_INTR0_RAW, 20), RB(R_GPWX_INTR0_STT, 20) },
            [1] = { RB(R_GPWX_INTR1_MSK, 20), RB(R_GPWX_INTR1_CLR, 20),
                    RB(R_GPWX_INTR1_RAW, 20), RB(R_GPWX_INTR1_STT, 20) },
        },
    },

    {
        .name = "X5",
        .o = RB(R_GPUVWX_O, 29), .oe = RB(R_GPUVWX_OE, 29),
        .i = RB(R_GPUVWX_I, 29), .ie = RB(R_GPUVWX_IE, 29),
        .ode = RB(NO_REG, 29),
        .pu = RB(R_GPUVWX_PU, 29), .pd = RB(R_GPUVWX_PD, 29),
        .func = { RB(R_FUNC1_UVWX_EN, 29), RB(R_FUNC2_UVWX_EN, 29),
                  RB(R_FUNC3_UVWX_EN, 29), RB(NO_REG, 29),
                  RB(NO_REG, 29) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 21), RB(R_GPWX_INTR0_CLR, 21),
                    RB(R_GPWX_INTR0_RAW, 21), RB(R_GPWX_INTR0_STT, 21) },
            [1] = { RB(R_GPWX_INTR1_MSK, 21), RB(R_GPWX_INTR1_CLR, 21),
                    RB(R_GPWX_INTR1_RAW, 21), RB(R_GPWX_INTR1_STT, 21) },
        },
    },

    {
        .name = "X6",
        .o = RB(R_GPUVWX_O, 30), .oe = RB(R_GPUVWX_OE, 30),
        .i = RB(R_GPUVWX_I, 30), .ie = RB(R_GPUVWX_IE, 30),
        .ode = RB(NO_REG, 30),
        .pu = RB(R_GPUVWX_PU, 30), .pd = RB(R_GPUVWX_PD, 30),
        .func = { RB(R_FUNC1_UVWX_EN, 30), RB(R_FUNC2_UVWX_EN, 30),
                  RB(R_FUNC3_UVWX_EN, 30), RB(NO_REG, 30),
                  RB(NO_REG, 30) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 22), RB(R_GPWX_INTR0_CLR, 22),
                    RB(R_GPWX_INTR0_RAW, 22), RB(R_GPWX_INTR0_STT, 22) },
            [1] = { RB(R_GPWX_INTR1_MSK, 22), RB(R_GPWX_INTR1_CLR, 22),
                    RB(R_GPWX_INTR1_RAW, 22), RB(R_GPWX_INTR1_STT, 22) },
        },
    },

    {
        .name = "X7",
        .o = RB(R_GPUVWX_O, 31), .oe = RB(R_GPUVWX_OE, 31),
        .i = RB(R_GPUVWX_I, 31), .ie = RB(R_GPUVWX_IE, 31),
        .ode = RB(NO_REG, 31),
        .pu = RB(R_GPUVWX_PU, 31), .pd = RB(R_GPUVWX_PD, 31),
        .func = { RB(R_FUNC1_UVWX_EN, 31), RB(R_FUNC2_UVWX_EN, 31),
                  RB(R_FUNC3_UVWX_EN, 31), RB(NO_REG, 31),
                  RB(NO_REG, 31) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPWX_INTR0_MSK, 23), RB(R_GPWX_INTR0_CLR, 23),
                    RB(R_GPWX_INTR0_RAW, 23), RB(R_GPWX_INTR0_STT, 23) },
            [1] = { RB(R_GPWX_INTR1_MSK, 23), RB(R_GPWX_INTR1_CLR, 23),
                    RB(R_GPWX_INTR1_RAW, 23), RB(R_GPWX_INTR1_STT, 23) },
        },
    },

    {
        .name = "Y0",
        .o = RB(R_GPYZEEFF_O, 0), .oe = RB(R_GPYZEEFF_OE, 0),
        .i = RB(R_GPYZEEFF_I, 0), .ie = RB(R_GPYZEEFF_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPYZEEFF_PU, 0), .pd = RB(R_GPYZEEFF_PD, 0),
        .func = { RB(NO_REG, 0), RB(R_FUNC2_YZEEFF_EN, 0),
                  RB(R_FUNC3_YZEEFF_EN, 0), RB(NO_REG, 0),
                  RB(NO_REG, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 0), RB(R_GPYZ_INTR0_CLR, 0),
                    RB(R_GPYZ_INTR0_RAW, 0), RB(R_GPYZ_INTR0_STT, 0) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 0), RB(R_GPYZ_INTR1_CLR, 0),
                    RB(R_GPYZ_INTR1_RAW, 0), RB(R_GPYZ_INTR1_STT, 0) },
        },
    },

    {
        .name = "Y1",
        .o = RB(R_GPYZEEFF_O, 1), .oe = RB(R_GPYZEEFF_OE, 1),
        .i = RB(R_GPYZEEFF_I, 1), .ie = RB(R_GPYZEEFF_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPYZEEFF_PU, 1), .pd = RB(R_GPYZEEFF_PD, 1),
        .func = { RB(NO_REG, 1), RB(R_FUNC2_YZEEFF_EN, 1),
                  RB(R_FUNC3_YZEEFF_EN, 1), RB(NO_REG, 1),
                  RB(NO_REG, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 1), RB(R_GPYZ_INTR0_CLR, 1),
                    RB(R_GPYZ_INTR0_RAW, 1), RB(R_GPYZ_INTR0_STT, 1) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 1), RB(R_GPYZ_INTR1_CLR, 1),
                    RB(R_GPYZ_INTR1_RAW, 1), RB(R_GPYZ_INTR1_STT, 1) },
        },
    },

    {
        .name = "Y2",
        .o = RB(R_GPYZEEFF_O, 2), .oe = RB(R_GPYZEEFF_OE, 2),
        .i = RB(R_GPYZEEFF_I, 2), .ie = RB(R_GPYZEEFF_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPYZEEFF_PU, 2), .pd = RB(R_GPYZEEFF_PD, 2),
        .func = { RB(NO_REG, 2), RB(R_FUNC2_YZEEFF_EN, 2),
                  RB(R_FUNC3_YZEEFF_EN, 2), RB(NO_REG, 2),
                  RB(NO_REG, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 2), RB(R_GPYZ_INTR0_CLR, 2),
                    RB(R_GPYZ_INTR0_RAW, 2), RB(R_GPYZ_INTR0_STT, 2) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 2), RB(R_GPYZ_INTR1_CLR, 2),
                    RB(R_GPYZ_INTR1_RAW, 2), RB(R_GPYZ_INTR1_STT, 2) },
        },
    },

    {
        .name = "Y3",
        .o = RB(R_GPYZEEFF_O, 3), .oe = RB(R_GPYZEEFF_OE, 3),
        .i = RB(R_GPYZEEFF_I, 3), .ie = RB(R_GPYZEEFF_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPYZEEFF_PU, 3), .pd = RB(R_GPYZEEFF_PD, 3),
        .func = { RB(NO_REG, 3), RB(R_FUNC2_YZEEFF_EN, 3),
                  RB(R_FUNC3_YZEEFF_EN, 3), RB(NO_REG, 3),
                  RB(NO_REG, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 3), RB(R_GPYZ_INTR0_CLR, 3),
                    RB(R_GPYZ_INTR0_RAW, 3), RB(R_GPYZ_INTR0_STT, 3) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 3), RB(R_GPYZ_INTR1_CLR, 3),
                    RB(R_GPYZ_INTR1_RAW, 3), RB(R_GPYZ_INTR1_STT, 3) },
        },
    },

    {
        .name = "Y4",
        .o = RB(R_GPYZEEFF_O, 4), .oe = RB(R_GPYZEEFF_OE, 4),
        .i = RB(R_GPYZEEFF_I, 4), .ie = RB(R_GPYZEEFF_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPYZEEFF_PU, 4), .pd = RB(R_GPYZEEFF_PD, 4),
        .func = { RB(NO_REG, 4), RB(R_FUNC2_YZEEFF_EN, 4),
                  RB(R_FUNC3_YZEEFF_EN, 4), RB(NO_REG, 4),
                  RB(NO_REG, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 4), RB(R_GPYZ_INTR0_CLR, 4),
                    RB(R_GPYZ_INTR0_RAW, 4), RB(R_GPYZ_INTR0_STT, 4) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 4), RB(R_GPYZ_INTR1_CLR, 4),
                    RB(R_GPYZ_INTR1_RAW, 4), RB(R_GPYZ_INTR1_STT, 4) },
        },
    },

    {
        .name = "Y5",
        .o = RB(R_GPYZEEFF_O, 5), .oe = RB(R_GPYZEEFF_OE, 5),
        .i = RB(R_GPYZEEFF_I, 5), .ie = RB(R_GPYZEEFF_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPYZEEFF_PU, 5), .pd = RB(R_GPYZEEFF_PD, 5),
        .func = { RB(NO_REG, 5), RB(R_FUNC2_YZEEFF_EN, 5),
                  RB(R_FUNC3_YZEEFF_EN, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 5), RB(R_GPYZ_INTR0_CLR, 5),
                    RB(R_GPYZ_INTR0_RAW, 5), RB(R_GPYZ_INTR0_STT, 5) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 5), RB(R_GPYZ_INTR1_CLR, 5),
                    RB(R_GPYZ_INTR1_RAW, 5), RB(R_GPYZ_INTR1_STT, 5) },
        },
    },

    {
        .name = "Y6",
        .o = RB(R_GPYZEEFF_O, 6), .oe = RB(R_GPYZEEFF_OE, 6),
        .i = RB(R_GPYZEEFF_I, 6), .ie = RB(R_GPYZEEFF_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPYZEEFF_PU, 6), .pd = RB(R_GPYZEEFF_PD, 6),
        .func = { RB(NO_REG, 6), RB(R_FUNC2_YZEEFF_EN, 6),
                  RB(R_FUNC3_YZEEFF_EN, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 6), RB(R_GPYZ_INTR0_CLR, 6),
                    RB(R_GPYZ_INTR0_RAW, 6), RB(R_GPYZ_INTR0_STT, 6) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 6), RB(R_GPYZ_INTR1_CLR, 6),
                    RB(R_GPYZ_INTR1_RAW, 6), RB(R_GPYZ_INTR1_STT, 6) },
        },
    },

    {
        .name = "Y7",
        .o = RB(R_GPYZEEFF_O, 7), .oe = RB(R_GPYZEEFF_OE, 7),
        .i = RB(R_GPYZEEFF_I, 7), .ie = RB(R_GPYZEEFF_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPYZEEFF_PU, 7), .pd = RB(R_GPYZEEFF_PD, 7),
        .func = { RB(NO_REG, 7), RB(R_FUNC2_YZEEFF_EN, 7),
                  RB(R_FUNC3_YZEEFF_EN, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 7), RB(R_GPYZ_INTR0_CLR, 7),
                    RB(R_GPYZ_INTR0_RAW, 7), RB(R_GPYZ_INTR0_STT, 7) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 7), RB(R_GPYZ_INTR1_CLR, 7),
                    RB(R_GPYZ_INTR1_RAW, 7), RB(R_GPYZ_INTR1_STT, 7) },
        },
    },

    {
        .name = "Z0",
        .o = RB(R_GPYZEEFF_O, 8), .oe = RB(R_GPYZEEFF_OE, 8),
        .i = RB(R_GPYZEEFF_I, 8), .ie = RB(R_GPYZEEFF_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPYZEEFF_PU, 8), .pd = RB(R_GPYZEEFF_PD, 8),
        .func = { RB(R_FUNC1_YZEEFF_EN, 8), RB(R_FUNC2_YZEEFF_EN, 8),
                  RB(NO_REG, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 16), RB(R_GPYZ_INTR0_CLR, 16),
                    RB(R_GPYZ_INTR0_RAW, 16), RB(R_GPYZ_INTR0_STT, 16) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 16), RB(R_GPYZ_INTR1_CLR, 16),
                    RB(R_GPYZ_INTR1_RAW, 16), RB(R_GPYZ_INTR1_STT, 16) },
        },
    },

    {
        .name = "Z1",
        .o = RB(R_GPYZEEFF_O, 9), .oe = RB(R_GPYZEEFF_OE, 9),
        .i = RB(R_GPYZEEFF_I, 9), .ie = RB(R_GPYZEEFF_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPYZEEFF_PU, 9), .pd = RB(R_GPYZEEFF_PD, 9),
        .func = { RB(R_FUNC1_YZEEFF_EN, 9), RB(R_FUNC2_YZEEFF_EN, 9),
                  RB(NO_REG, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 17), RB(R_GPYZ_INTR0_CLR, 17),
                    RB(R_GPYZ_INTR0_RAW, 17), RB(R_GPYZ_INTR0_STT, 17) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 17), RB(R_GPYZ_INTR1_CLR, 17),
                    RB(R_GPYZ_INTR1_RAW, 17), RB(R_GPYZ_INTR1_STT, 17) },
        },
    },

    {
        .name = "Z2",
        .o = RB(R_GPYZEEFF_O, 10), .oe = RB(R_GPYZEEFF_OE, 10),
        .i = RB(R_GPYZEEFF_I, 10), .ie = RB(R_GPYZEEFF_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPYZEEFF_PU, 10), .pd = RB(R_GPYZEEFF_PD, 10),
        .func = { RB(R_FUNC1_YZEEFF_EN, 10), RB(R_FUNC2_YZEEFF_EN, 10),
                  RB(NO_REG, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 18), RB(R_GPYZ_INTR0_CLR, 18),
                    RB(R_GPYZ_INTR0_RAW, 18), RB(R_GPYZ_INTR0_STT, 18) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 18), RB(R_GPYZ_INTR1_CLR, 18),
                    RB(R_GPYZ_INTR1_RAW, 18), RB(R_GPYZ_INTR1_STT, 18) },
        },
    },

    {
        .name = "Z3",
        .o = RB(R_GPYZEEFF_O, 11), .oe = RB(R_GPYZEEFF_OE, 11),
        .i = RB(R_GPYZEEFF_I, 11), .ie = RB(R_GPYZEEFF_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPYZEEFF_PU, 11), .pd = RB(R_GPYZEEFF_PD, 11),
        .func = { RB(R_FUNC1_YZEEFF_EN, 11), RB(R_FUNC2_YZEEFF_EN, 11),
                  RB(NO_REG, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 19), RB(R_GPYZ_INTR0_CLR, 19),
                    RB(R_GPYZ_INTR0_RAW, 19), RB(R_GPYZ_INTR0_STT, 19) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 19), RB(R_GPYZ_INTR1_CLR, 19),
                    RB(R_GPYZ_INTR1_RAW, 19), RB(R_GPYZ_INTR1_STT, 19) },
        },
    },

    {
        .name = "Z4",
        .o = RB(R_GPYZEEFF_O, 12), .oe = RB(R_GPYZEEFF_OE, 12),
        .i = RB(R_GPYZEEFF_I, 12), .ie = RB(R_GPYZEEFF_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPYZEEFF_PU, 12), .pd = RB(R_GPYZEEFF_PD, 12),
        .func = { RB(R_FUNC1_YZEEFF_EN, 12), RB(R_FUNC2_YZEEFF_EN, 12),
                  RB(NO_REG, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 20), RB(R_GPYZ_INTR0_CLR, 20),
                    RB(R_GPYZ_INTR0_RAW, 20), RB(R_GPYZ_INTR0_STT, 20) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 20), RB(R_GPYZ_INTR1_CLR, 20),
                    RB(R_GPYZ_INTR1_RAW, 20), RB(R_GPYZ_INTR1_STT, 20) },
        },
    },

    {
        .name = "Z5",
        .o = RB(R_GPYZEEFF_O, 13), .oe = RB(R_GPYZEEFF_OE, 13),
        .i = RB(R_GPYZEEFF_I, 13), .ie = RB(R_GPYZEEFF_IE, 13),
        .ode = RB(NO_REG, 13),
        .pu = RB(R_GPYZEEFF_PU, 13), .pd = RB(R_GPYZEEFF_PD, 13),
        .func = { RB(R_FUNC1_YZEEFF_EN, 13), RB(R_FUNC2_YZEEFF_EN, 13),
                  RB(NO_REG, 13), RB(NO_REG, 13),
                  RB(NO_REG, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 21), RB(R_GPYZ_INTR0_CLR, 21),
                    RB(R_GPYZ_INTR0_RAW, 21), RB(R_GPYZ_INTR0_STT, 21) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 21), RB(R_GPYZ_INTR1_CLR, 21),
                    RB(R_GPYZ_INTR1_RAW, 21), RB(R_GPYZ_INTR1_STT, 21) },
        },
    },

    {
        .name = "Z6",
        .o = RB(R_GPYZEEFF_O, 14), .oe = RB(R_GPYZEEFF_OE, 14),
        .i = RB(R_GPYZEEFF_I, 14), .ie = RB(R_GPYZEEFF_IE, 14),
        .ode = RB(NO_REG, 14),
        .pu = RB(R_GPYZEEFF_PU, 14), .pd = RB(R_GPYZEEFF_PD, 14),
        .func = { RB(R_FUNC1_YZEEFF_EN, 14), RB(R_FUNC2_YZEEFF_EN, 14),
                  RB(NO_REG, 14), RB(NO_REG, 14),
                  RB(NO_REG, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 22), RB(R_GPYZ_INTR0_CLR, 22),
                    RB(R_GPYZ_INTR0_RAW, 22), RB(R_GPYZ_INTR0_STT, 22) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 22), RB(R_GPYZ_INTR1_CLR, 22),
                    RB(R_GPYZ_INTR1_RAW, 22), RB(R_GPYZ_INTR1_STT, 22) },
        },
    },

    {
        .name = "Z7",
        .o = RB(R_GPYZEEFF_O, 15), .oe = RB(R_GPYZEEFF_OE, 15),
        .i = RB(R_GPYZEEFF_I, 15), .ie = RB(R_GPYZEEFF_IE, 15),
        .ode = RB(NO_REG, 15),
        .pu = RB(R_GPYZEEFF_PU, 15), .pd = RB(R_GPYZEEFF_PD, 15),
        .func = { RB(R_FUNC1_YZEEFF_EN, 15), RB(R_FUNC2_YZEEFF_EN, 15),
                  RB(NO_REG, 15), RB(NO_REG, 15),
                  RB(NO_REG, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPYZ_INTR0_MSK, 23), RB(R_GPYZ_INTR0_CLR, 23),
                    RB(R_GPYZ_INTR0_RAW, 23), RB(R_GPYZ_INTR0_STT, 23) },
            [1] = { RB(R_GPYZ_INTR1_MSK, 23), RB(R_GPYZ_INTR1_CLR, 23),
                    RB(R_GPYZ_INTR1_RAW, 23), RB(R_GPYZ_INTR1_STT, 23) },
        },
    },

    {
        .name = "EE0",
        .o = RB(R_GPYZEEFF_O, 16), .oe = RB(R_GPYZEEFF_OE, 16),
        .i = RB(R_GPYZEEFF_I, 16), .ie = RB(R_GPYZEEFF_IE, 16),
        .ode = RB(NO_REG, 16),
        .pu = RB(R_GPYZEEFF_PU, 16), .pd = RB(R_GPYZEEFF_PD, 16),
        .func = { RB(R_FUNC1_YZEEFF_EN, 16), RB(R_FUNC2_YZEEFF_EN, 16),
                  RB(NO_REG, 16), RB(NO_REG, 16),
                  RB(NO_REG, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 0), RB(R_GPEEFF_INTR0_CLR, 0),
                    RB(R_GPEEFF_INTR0_RAW, 0), RB(R_GPEEFF_INTR0_STT, 0) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 0), RB(R_GPEEFF_INTR1_CLR, 0),
                    RB(R_GPEEFF_INTR1_RAW, 0), RB(R_GPEEFF_INTR1_STT, 0) },
        },
    },

    {
        .name = "EE1",
        .o = RB(R_GPYZEEFF_O, 17), .oe = RB(R_GPYZEEFF_OE, 17),
        .i = RB(R_GPYZEEFF_I, 17), .ie = RB(R_GPYZEEFF_IE, 17),
        .ode = RB(NO_REG, 17),
        .pu = RB(R_GPYZEEFF_PU, 17), .pd = RB(R_GPYZEEFF_PD, 17),
        .func = { RB(R_FUNC1_YZEEFF_EN, 17), RB(R_FUNC2_YZEEFF_EN, 17),
                  RB(NO_REG, 17), RB(NO_REG, 17),
                  RB(NO_REG, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 1), RB(R_GPEEFF_INTR0_CLR, 1),
                    RB(R_GPEEFF_INTR0_RAW, 1), RB(R_GPEEFF_INTR0_STT, 1) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 1), RB(R_GPEEFF_INTR1_CLR, 1),
                    RB(R_GPEEFF_INTR1_RAW, 1), RB(R_GPEEFF_INTR1_STT, 1) },
        },
    },

    {
        .name = "EE2",
        .o = RB(R_GPYZEEFF_O, 18), .oe = RB(R_GPYZEEFF_OE, 18),
        .i = RB(R_GPYZEEFF_I, 18), .ie = RB(R_GPYZEEFF_IE, 18),
        .ode = RB(NO_REG, 18),
        .pu = RB(R_GPYZEEFF_PU, 18), .pd = RB(R_GPYZEEFF_PD, 18),
        .func = { RB(R_FUNC1_YZEEFF_EN, 18), RB(R_FUNC2_YZEEFF_EN, 18),
                  RB(NO_REG, 18), RB(NO_REG, 18),
                  RB(NO_REG, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 2), RB(R_GPEEFF_INTR0_CLR, 2),
                    RB(R_GPEEFF_INTR0_RAW, 2), RB(R_GPEEFF_INTR0_STT, 2) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 2), RB(R_GPEEFF_INTR1_CLR, 2),
                    RB(R_GPEEFF_INTR1_RAW, 2), RB(R_GPEEFF_INTR1_STT, 2) },
        },
    },

    {
        .name = "EE3",
        .o = RB(R_GPYZEEFF_O, 19), .oe = RB(R_GPYZEEFF_OE, 19),
        .i = RB(R_GPYZEEFF_I, 19), .ie = RB(R_GPYZEEFF_IE, 19),
        .ode = RB(NO_REG, 19),
        .pu = RB(R_GPYZEEFF_PU, 19), .pd = RB(R_GPYZEEFF_PD, 19),
        .func = { RB(R_FUNC1_YZEEFF_EN, 19), RB(R_FUNC2_YZEEFF_EN, 19),
                  RB(NO_REG, 19), RB(NO_REG, 19),
                  RB(NO_REG, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 3), RB(R_GPEEFF_INTR0_CLR, 3),
                    RB(R_GPEEFF_INTR0_RAW, 3), RB(R_GPEEFF_INTR0_STT, 3) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 3), RB(R_GPEEFF_INTR1_CLR, 3),
                    RB(R_GPEEFF_INTR1_RAW, 3), RB(R_GPEEFF_INTR1_STT, 3) },
        },
    },

    {
        .name = "EE4",
        .o = RB(R_GPYZEEFF_O, 20), .oe = RB(R_GPYZEEFF_OE, 20),
        .i = RB(R_GPYZEEFF_I, 20), .ie = RB(R_GPYZEEFF_IE, 20),
        .ode = RB(NO_REG, 20),
        .pu = RB(R_GPYZEEFF_PU, 20), .pd = RB(R_GPYZEEFF_PD, 20),
        .func = { RB(R_FUNC1_YZEEFF_EN, 20), RB(R_FUNC2_YZEEFF_EN, 20),
                  RB(NO_REG, 20), RB(NO_REG, 20),
                  RB(NO_REG, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 4), RB(R_GPEEFF_INTR0_CLR, 4),
                    RB(R_GPEEFF_INTR0_RAW, 4), RB(R_GPEEFF_INTR0_STT, 4) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 4), RB(R_GPEEFF_INTR1_CLR, 4),
                    RB(R_GPEEFF_INTR1_RAW, 4), RB(R_GPEEFF_INTR1_STT, 4) },
        },
    },

    {
        .name = "EE5",
        .o = RB(R_GPYZEEFF_O, 21), .oe = RB(R_GPYZEEFF_OE, 21),
        .i = RB(R_GPYZEEFF_I, 21), .ie = RB(R_GPYZEEFF_IE, 21),
        .ode = RB(NO_REG, 21),
        .pu = RB(R_GPYZEEFF_PU, 21), .pd = RB(R_GPYZEEFF_PD, 21),
        .func = { RB(R_FUNC1_YZEEFF_EN, 21), RB(R_FUNC2_YZEEFF_EN, 21),
                  RB(NO_REG, 21), RB(NO_REG, 21),
                  RB(NO_REG, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 5), RB(R_GPEEFF_INTR0_CLR, 5),
                    RB(R_GPEEFF_INTR0_RAW, 5), RB(R_GPEEFF_INTR0_STT, 5) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 5), RB(R_GPEEFF_INTR1_CLR, 5),
                    RB(R_GPEEFF_INTR1_RAW, 5), RB(R_GPEEFF_INTR1_STT, 5) },
        },
    },

    {
        .name = "EE6",
        .o = RB(R_GPYZEEFF_O, 22), .oe = RB(R_GPYZEEFF_OE, 22),
        .i = RB(R_GPYZEEFF_I, 22), .ie = RB(R_GPYZEEFF_IE, 22),
        .ode = RB(NO_REG, 22),
        .pu = RB(R_GPYZEEFF_PU, 22), .pd = RB(R_GPYZEEFF_PD, 22),
        .func = { RB(R_FUNC1_YZEEFF_EN, 22), RB(R_FUNC2_YZEEFF_EN, 22),
                  RB(NO_REG, 22), RB(NO_REG, 22),
                  RB(NO_REG, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 6), RB(R_GPEEFF_INTR0_CLR, 6),
                    RB(R_GPEEFF_INTR0_RAW, 6), RB(R_GPEEFF_INTR0_STT, 6) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 6), RB(R_GPEEFF_INTR1_CLR, 6),
                    RB(R_GPEEFF_INTR1_RAW, 6), RB(R_GPEEFF_INTR1_STT, 6) },
        },
    },

    {
        .name = "EE7",
        .o = RB(R_GPYZEEFF_O, 23), .oe = RB(R_GPYZEEFF_OE, 23),
        .i = RB(R_GPYZEEFF_I, 23), .ie = RB(R_GPYZEEFF_IE, 23),
        .ode = RB(NO_REG, 23),
        .pu = RB(R_GPYZEEFF_PU, 23), .pd = RB(R_GPYZEEFF_PD, 23),
        .func = { RB(R_FUNC1_YZEEFF_EN, 23), RB(R_FUNC2_YZEEFF_EN, 23),
                  RB(NO_REG, 23), RB(NO_REG, 23),
                  RB(NO_REG, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 7), RB(R_GPEEFF_INTR0_CLR, 7),
                    RB(R_GPEEFF_INTR0_RAW, 7), RB(R_GPEEFF_INTR0_STT, 7) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 7), RB(R_GPEEFF_INTR1_CLR, 7),
                    RB(R_GPEEFF_INTR1_RAW, 7), RB(R_GPEEFF_INTR1_STT, 7) },
        },
    },

    {
        .name = "FF0",
        .o = RB(R_GPYZEEFF_O, 24), .oe = RB(R_GPYZEEFF_OE, 24),
        .i = RB(R_GPYZEEFF_I, 24), .ie = RB(R_GPYZEEFF_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPYZEEFF_PU, 24), .pd = RB(R_GPYZEEFF_PD, 24),
        .func = { RB(R_FUNC1_YZEEFF_EN, 24), RB(R_FUNC2_YZEEFF_EN, 24),
                  RB(R_FUNC3_YZEEFF_EN, 24), RB(NO_REG, 24),
                  RB(NO_REG, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 16), RB(R_GPEEFF_INTR0_CLR, 16),
                    RB(R_GPEEFF_INTR0_RAW, 16), RB(R_GPEEFF_INTR0_STT, 16) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 16), RB(R_GPEEFF_INTR1_CLR, 16),
                    RB(R_GPEEFF_INTR1_RAW, 16), RB(R_GPEEFF_INTR1_STT, 16) },
        },
    },

    {
        .name = "FF1",
        .o = RB(R_GPYZEEFF_O, 25), .oe = RB(R_GPYZEEFF_OE, 25),
        .i = RB(R_GPYZEEFF_I, 25), .ie = RB(R_GPYZEEFF_IE, 25),
        .ode = RB(NO_REG, 25),
        .pu = RB(R_GPYZEEFF_PU, 25), .pd = RB(R_GPYZEEFF_PD, 25),
        .func = { RB(R_FUNC1_YZEEFF_EN, 25), RB(R_FUNC2_YZEEFF_EN, 25),
                  RB(R_FUNC3_YZEEFF_EN, 25), RB(NO_REG, 25),
                  RB(NO_REG, 25) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 17), RB(R_GPEEFF_INTR0_CLR, 17),
                    RB(R_GPEEFF_INTR0_RAW, 17), RB(R_GPEEFF_INTR0_STT, 17) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 17), RB(R_GPEEFF_INTR1_CLR, 17),
                    RB(R_GPEEFF_INTR1_RAW, 17), RB(R_GPEEFF_INTR1_STT, 17) },
        },
    },

    {
        .name = "FF2",
        .o = RB(R_GPYZEEFF_O, 26), .oe = RB(R_GPYZEEFF_OE, 26),
        .i = RB(R_GPYZEEFF_I, 26), .ie = RB(R_GPYZEEFF_IE, 26),
        .ode = RB(NO_REG, 26),
        .pu = RB(R_GPYZEEFF_PU, 26), .pd = RB(R_GPYZEEFF_PD, 26),
        .func = { RB(R_FUNC1_YZEEFF_EN, 26), RB(R_FUNC2_YZEEFF_EN, 26),
                  RB(R_FUNC3_YZEEFF_EN, 26), RB(NO_REG, 26),
                  RB(NO_REG, 26) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 18), RB(R_GPEEFF_INTR0_CLR, 18),
                    RB(R_GPEEFF_INTR0_RAW, 18), RB(R_GPEEFF_INTR0_STT, 18) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 18), RB(R_GPEEFF_INTR1_CLR, 18),
                    RB(R_GPEEFF_INTR1_RAW, 18), RB(R_GPEEFF_INTR1_STT, 18) },
        },
    },

    {
        .name = "FF3",
        .o = RB(R_GPYZEEFF_O, 27), .oe = RB(R_GPYZEEFF_OE, 27),
        .i = RB(R_GPYZEEFF_I, 27), .ie = RB(R_GPYZEEFF_IE, 27),
        .ode = RB(NO_REG, 27),
        .pu = RB(R_GPYZEEFF_PU, 27), .pd = RB(R_GPYZEEFF_PD, 27),
        .func = { RB(R_FUNC1_YZEEFF_EN, 27), RB(R_FUNC2_YZEEFF_EN, 27),
                  RB(R_FUNC3_YZEEFF_EN, 27), RB(NO_REG, 27),
                  RB(NO_REG, 27) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPEEFF_INTR0_MSK, 19), RB(R_GPEEFF_INTR0_CLR, 19),
                    RB(R_GPEEFF_INTR0_RAW, 19), RB(R_GPEEFF_INTR0_STT, 19) },
            [1] = { RB(R_GPEEFF_INTR1_MSK, 19), RB(R_GPEEFF_INTR1_CLR, 19),
                    RB(R_GPEEFF_INTR1_RAW, 19), RB(R_GPEEFF_INTR1_STT, 19) },
        },
    },

    {
        .name = "AA0",
        .o = RB(R_GPAABBCCDD_O, 0), .oe = RB(R_GPAABBCCDD_OE, 0),
        .i = RB(R_GPAABBCCDD_I, 0), .ie = RB(R_GPAABBCCDD_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPAABBCCDD_PU, 0), .pd = RB(R_GPAABBCCDD_PD, 0),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 0), RB(R_FUNC2_AABBCCDD_EN, 0),
                  RB(R_FUNC3_AABBCCDD_EN, 0), RB(R_FUNC4_AABBCCDD_EN, 0),
                  RB(R_FUNC5_AABBCCDD_EN, 0) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 0), RB(R_GPAABB_INTR0_CLR, 0),
                    RB(R_GPAABB_INTR0_RAW, 0), RB(R_GPAABB_INTR0_STT, 0) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 0), RB(R_GPAABB_INTR1_CLR, 0),
                    RB(R_GPAABB_INTR1_RAW, 0), RB(R_GPAABB_INTR1_STT, 0) },
        },
    },

    {
        .name = "AA1",
        .o = RB(R_GPAABBCCDD_O, 1), .oe = RB(R_GPAABBCCDD_OE, 1),
        .i = RB(R_GPAABBCCDD_I, 1), .ie = RB(R_GPAABBCCDD_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPAABBCCDD_PU, 1), .pd = RB(R_GPAABBCCDD_PD, 1),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 1), RB(R_FUNC2_AABBCCDD_EN, 1),
                  RB(R_FUNC3_AABBCCDD_EN, 1), RB(R_FUNC4_AABBCCDD_EN, 1),
                  RB(R_FUNC5_AABBCCDD_EN, 1) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 1), RB(R_GPAABB_INTR0_CLR, 1),
                    RB(R_GPAABB_INTR0_RAW, 1), RB(R_GPAABB_INTR0_STT, 1) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 1), RB(R_GPAABB_INTR1_CLR, 1),
                    RB(R_GPAABB_INTR1_RAW, 1), RB(R_GPAABB_INTR1_STT, 1) },
        },
    },

    {
        .name = "AA2",
        .o = RB(R_GPAABBCCDD_O, 2), .oe = RB(R_GPAABBCCDD_OE, 2),
        .i = RB(R_GPAABBCCDD_I, 2), .ie = RB(R_GPAABBCCDD_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPAABBCCDD_PU, 2), .pd = RB(R_GPAABBCCDD_PD, 2),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 2), RB(R_FUNC2_AABBCCDD_EN, 2),
                  RB(R_FUNC3_AABBCCDD_EN, 2), RB(R_FUNC4_AABBCCDD_EN, 2),
                  RB(R_FUNC5_AABBCCDD_EN, 2) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 2), RB(R_GPAABB_INTR0_CLR, 2),
                    RB(R_GPAABB_INTR0_RAW, 2), RB(R_GPAABB_INTR0_STT, 2) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 2), RB(R_GPAABB_INTR1_CLR, 2),
                    RB(R_GPAABB_INTR1_RAW, 2), RB(R_GPAABB_INTR1_STT, 2) },
        },
    },

    {
        .name = "AA3",
        .o = RB(R_GPAABBCCDD_O, 3), .oe = RB(R_GPAABBCCDD_OE, 3),
        .i = RB(R_GPAABBCCDD_I, 3), .ie = RB(R_GPAABBCCDD_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPAABBCCDD_PU, 3), .pd = RB(R_GPAABBCCDD_PD, 3),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 3), RB(R_FUNC2_AABBCCDD_EN, 3),
                  RB(R_FUNC3_AABBCCDD_EN, 3), RB(R_FUNC4_AABBCCDD_EN, 3),
                  RB(R_FUNC5_AABBCCDD_EN, 3) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 3), RB(R_GPAABB_INTR0_CLR, 3),
                    RB(R_GPAABB_INTR0_RAW, 3), RB(R_GPAABB_INTR0_STT, 3) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 3), RB(R_GPAABB_INTR1_CLR, 3),
                    RB(R_GPAABB_INTR1_RAW, 3), RB(R_GPAABB_INTR1_STT, 3) },
        },
    },

    {
        .name = "AA4",
        .o = RB(R_GPAABBCCDD_O, 4), .oe = RB(R_GPAABBCCDD_OE, 4),
        .i = RB(R_GPAABBCCDD_I, 4), .ie = RB(R_GPAABBCCDD_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPAABBCCDD_PU, 4), .pd = RB(R_GPAABBCCDD_PD, 4),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 4), RB(R_FUNC2_AABBCCDD_EN, 4),
                  RB(R_FUNC3_AABBCCDD_EN, 4), RB(R_FUNC4_AABBCCDD_EN, 4),
                  RB(R_FUNC5_AABBCCDD_EN, 4) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 4), RB(R_GPAABB_INTR0_CLR, 4),
                    RB(R_GPAABB_INTR0_RAW, 4), RB(R_GPAABB_INTR0_STT, 4) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 4), RB(R_GPAABB_INTR1_CLR, 4),
                    RB(R_GPAABB_INTR1_RAW, 4), RB(R_GPAABB_INTR1_STT, 4) },
        },
    },

    {
        .name = "AA5",
        .o = RB(R_GPAABBCCDD_O, 5), .oe = RB(R_GPAABBCCDD_OE, 5),
        .i = RB(R_GPAABBCCDD_I, 5), .ie = RB(R_GPAABBCCDD_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPAABBCCDD_PU, 5), .pd = RB(R_GPAABBCCDD_PD, 5),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 5), RB(R_FUNC2_AABBCCDD_EN, 5),
                  RB(R_FUNC3_AABBCCDD_EN, 5), RB(R_FUNC4_AABBCCDD_EN, 5),
                  RB(R_FUNC5_AABBCCDD_EN, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 5), RB(R_GPAABB_INTR0_CLR, 5),
                    RB(R_GPAABB_INTR0_RAW, 5), RB(R_GPAABB_INTR0_STT, 5) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 5), RB(R_GPAABB_INTR1_CLR, 5),
                    RB(R_GPAABB_INTR1_RAW, 5), RB(R_GPAABB_INTR1_STT, 5) },
        },
    },

    {
        .name = "AA6",
        .o = RB(R_GPAABBCCDD_O, 6), .oe = RB(R_GPAABBCCDD_OE, 6),
        .i = RB(R_GPAABBCCDD_I, 6), .ie = RB(R_GPAABBCCDD_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPAABBCCDD_PU, 6), .pd = RB(R_GPAABBCCDD_PD, 6),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 6), RB(R_FUNC2_AABBCCDD_EN, 6),
                  RB(R_FUNC3_AABBCCDD_EN, 6), RB(R_FUNC4_AABBCCDD_EN, 6),
                  RB(R_FUNC5_AABBCCDD_EN, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 6), RB(R_GPAABB_INTR0_CLR, 6),
                    RB(R_GPAABB_INTR0_RAW, 6), RB(R_GPAABB_INTR0_STT, 6) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 6), RB(R_GPAABB_INTR1_CLR, 6),
                    RB(R_GPAABB_INTR1_RAW, 6), RB(R_GPAABB_INTR1_STT, 6) },
        },
    },

    {
        .name = "AA7",
        .o = RB(R_GPAABBCCDD_O, 7), .oe = RB(R_GPAABBCCDD_OE, 7),
        .i = RB(R_GPAABBCCDD_I, 7), .ie = RB(R_GPAABBCCDD_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPAABBCCDD_PU, 7), .pd = RB(R_GPAABBCCDD_PD, 7),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 7), RB(R_FUNC2_AABBCCDD_EN, 7),
                  RB(R_FUNC3_AABBCCDD_EN, 7), RB(R_FUNC4_AABBCCDD_EN, 7),
                  RB(R_FUNC5_AABBCCDD_EN, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 7), RB(R_GPAABB_INTR0_CLR, 7),
                    RB(R_GPAABB_INTR0_RAW, 7), RB(R_GPAABB_INTR0_STT, 7) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 7), RB(R_GPAABB_INTR1_CLR, 7),
                    RB(R_GPAABB_INTR1_RAW, 7), RB(R_GPAABB_INTR1_STT, 7) },
        },
    },

    {
        .name = "BB0",
        .o = RB(R_GPAABBCCDD_O, 8), .oe = RB(R_GPAABBCCDD_OE, 8),
        .i = RB(R_GPAABBCCDD_I, 8), .ie = RB(R_GPAABBCCDD_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPAABBCCDD_PU, 8), .pd = RB(R_GPAABBCCDD_PD, 8),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 16), RB(R_GPAABB_INTR0_CLR, 16),
                    RB(R_GPAABB_INTR0_RAW, 16), RB(R_GPAABB_INTR0_STT, 16) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 16), RB(R_GPAABB_INTR1_CLR, 16),
                    RB(R_GPAABB_INTR1_RAW, 16), RB(R_GPAABB_INTR1_STT, 16) },
        },
    },

    {
        .name = "BB1",
        .o = RB(R_GPAABBCCDD_O, 9), .oe = RB(R_GPAABBCCDD_OE, 9),
        .i = RB(R_GPAABBCCDD_I, 9), .ie = RB(R_GPAABBCCDD_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPAABBCCDD_PU, 9), .pd = RB(R_GPAABBCCDD_PD, 9),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 17), RB(R_GPAABB_INTR0_CLR, 17),
                    RB(R_GPAABB_INTR0_RAW, 17), RB(R_GPAABB_INTR0_STT, 17) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 17), RB(R_GPAABB_INTR1_CLR, 17),
                    RB(R_GPAABB_INTR1_RAW, 17), RB(R_GPAABB_INTR1_STT, 17) },
        },
    },

    {
        .name = "BB2",
        .o = RB(R_GPAABBCCDD_O, 10), .oe = RB(R_GPAABBCCDD_OE, 10),
        .i = RB(R_GPAABBCCDD_I, 10), .ie = RB(R_GPAABBCCDD_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPAABBCCDD_PU, 10), .pd = RB(R_GPAABBCCDD_PD, 10),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 18), RB(R_GPAABB_INTR0_CLR, 18),
                    RB(R_GPAABB_INTR0_RAW, 18), RB(R_GPAABB_INTR0_STT, 18) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 18), RB(R_GPAABB_INTR1_CLR, 18),
                    RB(R_GPAABB_INTR1_RAW, 18), RB(R_GPAABB_INTR1_STT, 18) },
        },
    },

    {
        .name = "BB3",
        .o = RB(R_GPAABBCCDD_O, 11), .oe = RB(R_GPAABBCCDD_OE, 11),
        .i = RB(R_GPAABBCCDD_I, 11), .ie = RB(R_GPAABBCCDD_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPAABBCCDD_PU, 11), .pd = RB(R_GPAABBCCDD_PD, 11),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 19), RB(R_GPAABB_INTR0_CLR, 19),
                    RB(R_GPAABB_INTR0_RAW, 19), RB(R_GPAABB_INTR0_STT, 19) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 19), RB(R_GPAABB_INTR1_CLR, 19),
                    RB(R_GPAABB_INTR1_RAW, 19), RB(R_GPAABB_INTR1_STT, 19) },
        },
    },

    {
        .name = "BB4",
        .o = RB(R_GPAABBCCDD_O, 12), .oe = RB(R_GPAABBCCDD_OE, 12),
        .i = RB(R_GPAABBCCDD_I, 12), .ie = RB(R_GPAABBCCDD_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPAABBCCDD_PU, 12), .pd = RB(R_GPAABBCCDD_PD, 12),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 20), RB(R_GPAABB_INTR0_CLR, 20),
                    RB(R_GPAABB_INTR0_RAW, 20), RB(R_GPAABB_INTR0_STT, 20) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 20), RB(R_GPAABB_INTR1_CLR, 20),
                    RB(R_GPAABB_INTR1_RAW, 20), RB(R_GPAABB_INTR1_STT, 20) },
        },
    },

    {
        .name = "BB5",
        .o = RB(R_GPAABBCCDD_O, 13), .oe = RB(R_GPAABBCCDD_OE, 13),
        .i = RB(R_GPAABBCCDD_I, 13), .ie = RB(R_GPAABBCCDD_IE, 13),
        .ode = RB(NO_REG, 13),
        .pu = RB(R_GPAABBCCDD_PU, 13), .pd = RB(R_GPAABBCCDD_PD, 13),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 13), RB(NO_REG, 13),
                  RB(NO_REG, 13), RB(NO_REG, 13),
                  RB(NO_REG, 13) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 21), RB(R_GPAABB_INTR0_CLR, 21),
                    RB(R_GPAABB_INTR0_RAW, 21), RB(R_GPAABB_INTR0_STT, 21) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 21), RB(R_GPAABB_INTR1_CLR, 21),
                    RB(R_GPAABB_INTR1_RAW, 21), RB(R_GPAABB_INTR1_STT, 21) },
        },
    },

    {
        .name = "BB6",
        .o = RB(R_GPAABBCCDD_O, 14), .oe = RB(R_GPAABBCCDD_OE, 14),
        .i = RB(R_GPAABBCCDD_I, 14), .ie = RB(R_GPAABBCCDD_IE, 14),
        .ode = RB(NO_REG, 14),
        .pu = RB(R_GPAABBCCDD_PU, 14), .pd = RB(R_GPAABBCCDD_PD, 14),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 14), RB(NO_REG, 14),
                  RB(NO_REG, 14), RB(NO_REG, 14),
                  RB(NO_REG, 14) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 22), RB(R_GPAABB_INTR0_CLR, 22),
                    RB(R_GPAABB_INTR0_RAW, 22), RB(R_GPAABB_INTR0_STT, 22) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 22), RB(R_GPAABB_INTR1_CLR, 22),
                    RB(R_GPAABB_INTR1_RAW, 22), RB(R_GPAABB_INTR1_STT, 22) },
        },
    },

    {
        .name = "BB7",
        .o = RB(R_GPAABBCCDD_O, 15), .oe = RB(R_GPAABBCCDD_OE, 15),
        .i = RB(R_GPAABBCCDD_I, 15), .ie = RB(R_GPAABBCCDD_IE, 15),
        .ode = RB(NO_REG, 15),
        .pu = RB(R_GPAABBCCDD_PU, 15), .pd = RB(R_GPAABBCCDD_PD, 15),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 15), RB(NO_REG, 15),
                  RB(NO_REG, 15), RB(NO_REG, 15),
                  RB(NO_REG, 15) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAABB_INTR0_MSK, 23), RB(R_GPAABB_INTR0_CLR, 23),
                    RB(R_GPAABB_INTR0_RAW, 23), RB(R_GPAABB_INTR0_STT, 23) },
            [1] = { RB(R_GPAABB_INTR1_MSK, 23), RB(R_GPAABB_INTR1_CLR, 23),
                    RB(R_GPAABB_INTR1_RAW, 23), RB(R_GPAABB_INTR1_STT, 23) },
        },
    },

    {
        .name = "CC0",
        .o = RB(R_GPAABBCCDD_O, 16), .oe = RB(R_GPAABBCCDD_OE, 16),
        .i = RB(R_GPAABBCCDD_I, 16), .ie = RB(R_GPAABBCCDD_IE, 16),
        .ode = RB(NO_REG, 16),
        .pu = RB(R_GPAABBCCDD_PU, 16), .pd = RB(R_GPAABBCCDD_PD, 16),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 16), RB(NO_REG, 16),
                  RB(NO_REG, 16), RB(NO_REG, 16),
                  RB(NO_REG, 16) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 0), RB(R_GPCCDD_INTR0_CLR, 0),
                    RB(R_GPCCDD_INTR0_RAW, 0), RB(R_GPCCDD_INTR0_STT, 0) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 0), RB(R_GPCCDD_INTR1_CLR, 0),
                    RB(R_GPCCDD_INTR1_RAW, 0), RB(R_GPCCDD_INTR1_STT, 0) },
        },
    },

    {
        .name = "CC1",
        .o = RB(R_GPAABBCCDD_O, 17), .oe = RB(R_GPAABBCCDD_OE, 17),
        .i = RB(R_GPAABBCCDD_I, 17), .ie = RB(R_GPAABBCCDD_IE, 17),
        .ode = RB(NO_REG, 17),
        .pu = RB(R_GPAABBCCDD_PU, 17), .pd = RB(R_GPAABBCCDD_PD, 17),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 17), RB(NO_REG, 17),
                  RB(NO_REG, 17), RB(NO_REG, 17),
                  RB(NO_REG, 17) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 1), RB(R_GPCCDD_INTR0_CLR, 1),
                    RB(R_GPCCDD_INTR0_RAW, 1), RB(R_GPCCDD_INTR0_STT, 1) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 1), RB(R_GPCCDD_INTR1_CLR, 1),
                    RB(R_GPCCDD_INTR1_RAW, 1), RB(R_GPCCDD_INTR1_STT, 1) },
        },
    },

    {
        .name = "CC2",
        .o = RB(R_GPAABBCCDD_O, 18), .oe = RB(R_GPAABBCCDD_OE, 18),
        .i = RB(R_GPAABBCCDD_I, 18), .ie = RB(R_GPAABBCCDD_IE, 18),
        .ode = RB(NO_REG, 18),
        .pu = RB(R_GPAABBCCDD_PU, 18), .pd = RB(R_GPAABBCCDD_PD, 18),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 18), RB(NO_REG, 18),
                  RB(NO_REG, 18), RB(NO_REG, 18),
                  RB(NO_REG, 18) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 2), RB(R_GPCCDD_INTR0_CLR, 2),
                    RB(R_GPCCDD_INTR0_RAW, 2), RB(R_GPCCDD_INTR0_STT, 2) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 2), RB(R_GPCCDD_INTR1_CLR, 2),
                    RB(R_GPCCDD_INTR1_RAW, 2), RB(R_GPCCDD_INTR1_STT, 2) },
        },
    },

    {
        .name = "CC3",
        .o = RB(R_GPAABBCCDD_O, 19), .oe = RB(R_GPAABBCCDD_OE, 19),
        .i = RB(R_GPAABBCCDD_I, 19), .ie = RB(R_GPAABBCCDD_IE, 19),
        .ode = RB(NO_REG, 19),
        .pu = RB(R_GPAABBCCDD_PU, 19), .pd = RB(R_GPAABBCCDD_PD, 19),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 19), RB(NO_REG, 19),
                  RB(NO_REG, 19), RB(NO_REG, 19),
                  RB(NO_REG, 19) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 3), RB(R_GPCCDD_INTR0_CLR, 3),
                    RB(R_GPCCDD_INTR0_RAW, 3), RB(R_GPCCDD_INTR0_STT, 3) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 3), RB(R_GPCCDD_INTR1_CLR, 3),
                    RB(R_GPCCDD_INTR1_RAW, 3), RB(R_GPCCDD_INTR1_STT, 3) },
        },
    },

    {
        .name = "CC4",
        .o = RB(R_GPAABBCCDD_O, 20), .oe = RB(R_GPAABBCCDD_OE, 20),
        .i = RB(R_GPAABBCCDD_I, 20), .ie = RB(R_GPAABBCCDD_IE, 20),
        .ode = RB(NO_REG, 20),
        .pu = RB(R_GPAABBCCDD_PU, 20), .pd = RB(R_GPAABBCCDD_PD, 20),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 20), RB(NO_REG, 20),
                  RB(NO_REG, 20), RB(NO_REG, 20),
                  RB(NO_REG, 20) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 4), RB(R_GPCCDD_INTR0_CLR, 4),
                    RB(R_GPCCDD_INTR0_RAW, 4), RB(R_GPCCDD_INTR0_STT, 4) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 4), RB(R_GPCCDD_INTR1_CLR, 4),
                    RB(R_GPCCDD_INTR1_RAW, 4), RB(R_GPCCDD_INTR1_STT, 4) },
        },
    },

    {
        .name = "CC5",
        .o = RB(R_GPAABBCCDD_O, 21), .oe = RB(R_GPAABBCCDD_OE, 21),
        .i = RB(R_GPAABBCCDD_I, 21), .ie = RB(R_GPAABBCCDD_IE, 21),
        .ode = RB(NO_REG, 21),
        .pu = RB(R_GPAABBCCDD_PU, 21), .pd = RB(R_GPAABBCCDD_PD, 21),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 21), RB(NO_REG, 21),
                  RB(NO_REG, 21), RB(NO_REG, 21),
                  RB(NO_REG, 21) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 5), RB(R_GPCCDD_INTR0_CLR, 5),
                    RB(R_GPCCDD_INTR0_RAW, 5), RB(R_GPCCDD_INTR0_STT, 5) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 5), RB(R_GPCCDD_INTR1_CLR, 5),
                    RB(R_GPCCDD_INTR1_RAW, 5), RB(R_GPCCDD_INTR1_STT, 5) },
        },
    },

    {
        .name = "CC6",
        .o = RB(R_GPAABBCCDD_O, 22), .oe = RB(R_GPAABBCCDD_OE, 22),
        .i = RB(R_GPAABBCCDD_I, 22), .ie = RB(R_GPAABBCCDD_IE, 22),
        .ode = RB(NO_REG, 22),
        .pu = RB(R_GPAABBCCDD_PU, 22), .pd = RB(R_GPAABBCCDD_PD, 22),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 22), RB(NO_REG, 22),
                  RB(NO_REG, 22), RB(NO_REG, 22),
                  RB(NO_REG, 22) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 6), RB(R_GPCCDD_INTR0_CLR, 6),
                    RB(R_GPCCDD_INTR0_RAW, 6), RB(R_GPCCDD_INTR0_STT, 6) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 6), RB(R_GPCCDD_INTR1_CLR, 6),
                    RB(R_GPCCDD_INTR1_RAW, 6), RB(R_GPCCDD_INTR1_STT, 6) },
        },
    },

    {
        .name = "CC7",
        .o = RB(R_GPAABBCCDD_O, 23), .oe = RB(R_GPAABBCCDD_OE, 23),
        .i = RB(R_GPAABBCCDD_I, 23), .ie = RB(R_GPAABBCCDD_IE, 23),
        .ode = RB(NO_REG, 23),
        .pu = RB(R_GPAABBCCDD_PU, 23), .pd = RB(R_GPAABBCCDD_PD, 23),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 23), RB(NO_REG, 23),
                  RB(NO_REG, 23), RB(NO_REG, 23),
                  RB(NO_REG, 23) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 7), RB(R_GPCCDD_INTR0_CLR, 7),
                    RB(R_GPCCDD_INTR0_RAW, 7), RB(R_GPCCDD_INTR0_STT, 7) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 7), RB(R_GPCCDD_INTR1_CLR, 7),
                    RB(R_GPCCDD_INTR1_RAW, 7), RB(R_GPCCDD_INTR1_STT, 7) },
        },
    },

    {
        .name = "DD0",
        .o = RB(R_GPAABBCCDD_O, 24), .oe = RB(R_GPAABBCCDD_OE, 24),
        .i = RB(R_GPAABBCCDD_I, 24), .ie = RB(R_GPAABBCCDD_IE, 24),
        .ode = RB(NO_REG, 24),
        .pu = RB(R_GPAABBCCDD_PU, 24), .pd = RB(R_GPAABBCCDD_PD, 24),
        .func = { RB(R_FUNC1_AABBCCDD_EN, 24), RB(NO_REG, 24),
                  RB(NO_REG, 24), RB(NO_REG, 24),
                  RB(NO_REG, 24) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPCCDD_INTR0_MSK, 16), RB(R_GPCCDD_INTR0_CLR, 16),
                    RB(R_GPCCDD_INTR0_RAW, 16), RB(R_GPCCDD_INTR0_STT, 16) },
            [1] = { RB(R_GPCCDD_INTR1_MSK, 16), RB(R_GPCCDD_INTR1_CLR, 16),
                    RB(R_GPCCDD_INTR1_RAW, 16), RB(R_GPCCDD_INTR1_STT, 16) },
        },
    },

    {
        .name = "JTAGMS0",
        .o = RB(R_GPJTAGMS_O, 0), .oe = RB(R_GPJTAGMS_OE, 0),
        .i = RB(R_GPJTAGMS_I, 0), .ie = RB(R_GPJTAGMS_IE, 0),
        .ode = RB(NO_REG, 0),
        .pu = RB(R_GPJTAGMS_PU, 0), .pd = RB(R_GPJTAGMS_PD, 0),
        .func = { RB(R_FUNC1_JTAGMS_EN, 0), RB(R_FUNC2_JTAGMS_EN, 0),
                  RB(NO_REG, 0), RB(NO_REG, 0),
                  RB(NO_REG, 0) },
        .gpio_func = 1,
        .intr = {
            [0] = { RB(R_GPJTAGMS_INTR0_MSK, 0), RB(R_GPJTAGMS_INTR0_CLR, 0),
                    RB(R_GPJTAGMS_INTR0_RAW, 0), RB(R_GPJTAGMS_INTR0_STT, 0) },
            [1] = { RB(R_GPJTAGMS_INTR1_MSK, 0), RB(R_GPJTAGMS_INTR1_CLR, 0),
                    RB(R_GPJTAGMS_INTR1_RAW, 0), RB(R_GPJTAGMS_INTR1_STT, 0) },
        },
    },

    {
        .name = "JTAGMS1",
        .o = RB(R_GPJTAGMS_O, 1), .oe = RB(R_GPJTAGMS_OE, 1),
        .i = RB(R_GPJTAGMS_I, 1), .ie = RB(R_GPJTAGMS_IE, 1),
        .ode = RB(NO_REG, 1),
        .pu = RB(R_GPJTAGMS_PU, 1), .pd = RB(R_GPJTAGMS_PD, 1),
        .func = { RB(R_FUNC1_JTAGMS_EN, 1), RB(R_FUNC2_JTAGMS_EN, 1),
                  RB(NO_REG, 1), RB(NO_REG, 1),
                  RB(NO_REG, 1) },
        .gpio_func = 1,
        .intr = {
            [0] = { RB(R_GPJTAGMS_INTR0_MSK, 1), RB(R_GPJTAGMS_INTR0_CLR, 1),
                    RB(R_GPJTAGMS_INTR0_RAW, 1), RB(R_GPJTAGMS_INTR0_STT, 1) },
            [1] = { RB(R_GPJTAGMS_INTR1_MSK, 1), RB(R_GPJTAGMS_INTR1_CLR, 1),
                    RB(R_GPJTAGMS_INTR1_RAW, 1), RB(R_GPJTAGMS_INTR1_STT, 1) },
        },
    },

    {
        .name = "JTAGMS2",
        .o = RB(R_GPJTAGMS_O, 2), .oe = RB(R_GPJTAGMS_OE, 2),
        .i = RB(R_GPJTAGMS_I, 2), .ie = RB(R_GPJTAGMS_IE, 2),
        .ode = RB(NO_REG, 2),
        .pu = RB(R_GPJTAGMS_PU, 2), .pd = RB(R_GPJTAGMS_PD, 2),
        .func = { RB(R_FUNC1_JTAGMS_EN, 2), RB(R_FUNC2_JTAGMS_EN, 2),
                  RB(NO_REG, 2), RB(NO_REG, 2),
                  RB(NO_REG, 2) },
        .gpio_func = 1,
        .intr = {
            [0] = { RB(R_GPJTAGMS_INTR0_MSK, 2), RB(R_GPJTAGMS_INTR0_CLR, 2),
                    RB(R_GPJTAGMS_INTR0_RAW, 2), RB(R_GPJTAGMS_INTR0_STT, 2) },
            [1] = { RB(R_GPJTAGMS_INTR1_MSK, 2), RB(R_GPJTAGMS_INTR1_CLR, 2),
                    RB(R_GPJTAGMS_INTR1_RAW, 2), RB(R_GPJTAGMS_INTR1_STT, 2) },
        },
    },

    {
        .name = "JTAGMS3",
        .o = RB(R_GPJTAGMS_O, 3), .oe = RB(R_GPJTAGMS_OE, 3),
        .i = RB(R_GPJTAGMS_I, 3), .ie = RB(R_GPJTAGMS_IE, 3),
        .ode = RB(NO_REG, 3),
        .pu = RB(R_GPJTAGMS_PU, 3), .pd = RB(R_GPJTAGMS_PD, 3),
        .func = { RB(R_FUNC1_JTAGMS_EN, 3), RB(R_FUNC2_JTAGMS_EN, 3),
                  RB(NO_REG, 3), RB(NO_REG, 3),
                  RB(NO_REG, 3) },
        .gpio_func = 1,
        .intr = {
            [0] = { RB(R_GPJTAGMS_INTR0_MSK, 3), RB(R_GPJTAGMS_INTR0_CLR, 3),
                    RB(R_GPJTAGMS_INTR0_RAW, 3), RB(R_GPJTAGMS_INTR0_STT, 3) },
            [1] = { RB(R_GPJTAGMS_INTR1_MSK, 3), RB(R_GPJTAGMS_INTR1_CLR, 3),
                    RB(R_GPJTAGMS_INTR1_RAW, 3), RB(R_GPJTAGMS_INTR1_STT, 3) },
        },
    },

    {
        .name = "JTAGMS4",
        .o = RB(R_GPJTAGMS_O, 4), .oe = RB(R_GPJTAGMS_OE, 4),
        .i = RB(R_GPJTAGMS_I, 4), .ie = RB(R_GPJTAGMS_IE, 4),
        .ode = RB(NO_REG, 4),
        .pu = RB(R_GPJTAGMS_PU, 4), .pd = RB(R_GPJTAGMS_PD, 4),
        .func = { RB(R_FUNC1_JTAGMS_EN, 4), RB(R_FUNC2_JTAGMS_EN, 4),
                  RB(NO_REG, 4), RB(NO_REG, 4),
                  RB(NO_REG, 4) },
        .gpio_func = 1,
        .intr = {
            [0] = { RB(R_GPJTAGMS_INTR0_MSK, 4), RB(R_GPJTAGMS_INTR0_CLR, 4),
                    RB(R_GPJTAGMS_INTR0_RAW, 4), RB(R_GPJTAGMS_INTR0_STT, 4) },
            [1] = { RB(R_GPJTAGMS_INTR1_MSK, 4), RB(R_GPJTAGMS_INTR1_CLR, 4),
                    RB(R_GPJTAGMS_INTR1_RAW, 4), RB(R_GPJTAGMS_INTR1_STT, 4) },
        },
    },

    {
        .name = "AIO0",
        .o = RB(R_GPJTAGMS_O, 5), .oe = RB(R_GPJTAGMS_OE, 5),
        .i = RB(R_GPJTAGMS_I, 5), .ie = RB(R_GPJTAGMS_IE, 5),
        .ode = RB(NO_REG, 5),
        .pu = RB(R_GPJTAGMS_PU, 5), .pd = RB(R_GPJTAGMS_PD, 5),
        .func = { RB(NO_REG, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5), RB(NO_REG, 5),
                  RB(NO_REG, 5) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 0), RB(R_GPAIO_INTR0_CLR, 0),
                    RB(R_GPAIO_INTR0_RAW, 0), RB(R_GPAIO_INTR0_STT, 0) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 0), RB(R_GPAIO_INTR1_CLR, 0),
                    RB(R_GPAIO_INTR1_RAW, 0), RB(R_GPAIO_INTR1_STT, 0) },
        },
    },

    {
        .name = "AIO1",
        .o = RB(R_GPJTAGMS_O, 6), .oe = RB(R_GPJTAGMS_OE, 6),
        .i = RB(R_GPJTAGMS_I, 6), .ie = RB(R_GPJTAGMS_IE, 6),
        .ode = RB(NO_REG, 6),
        .pu = RB(R_GPJTAGMS_PU, 6), .pd = RB(R_GPJTAGMS_PD, 6),
        .func = { RB(NO_REG, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6), RB(NO_REG, 6),
                  RB(NO_REG, 6) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 1), RB(R_GPAIO_INTR0_CLR, 1),
                    RB(R_GPAIO_INTR0_RAW, 1), RB(R_GPAIO_INTR0_STT, 1) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 1), RB(R_GPAIO_INTR1_CLR, 1),
                    RB(R_GPAIO_INTR1_RAW, 1), RB(R_GPAIO_INTR1_STT, 1) },
        },
    },

    {
        .name = "AIO2",
        .o = RB(R_GPJTAGMS_O, 7), .oe = RB(R_GPJTAGMS_OE, 7),
        .i = RB(R_GPJTAGMS_I, 7), .ie = RB(R_GPJTAGMS_IE, 7),
        .ode = RB(NO_REG, 7),
        .pu = RB(R_GPJTAGMS_PU, 7), .pd = RB(R_GPJTAGMS_PD, 7),
        .func = { RB(NO_REG, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7), RB(NO_REG, 7),
                  RB(NO_REG, 7) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 2), RB(R_GPAIO_INTR0_CLR, 2),
                    RB(R_GPAIO_INTR0_RAW, 2), RB(R_GPAIO_INTR0_STT, 2) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 2), RB(R_GPAIO_INTR1_CLR, 2),
                    RB(R_GPAIO_INTR1_RAW, 2), RB(R_GPAIO_INTR1_STT, 2) },
        },
    },

    {
        .name = "AIO3",
        .o = RB(R_GPJTAGMS_O, 8), .oe = RB(R_GPJTAGMS_OE, 8),
        .i = RB(R_GPJTAGMS_I, 8), .ie = RB(R_GPJTAGMS_IE, 8),
        .ode = RB(NO_REG, 8),
        .pu = RB(R_GPJTAGMS_PU, 8), .pd = RB(R_GPJTAGMS_PD, 8),
        .func = { RB(NO_REG, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8), RB(NO_REG, 8),
                  RB(NO_REG, 8) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 3), RB(R_GPAIO_INTR0_CLR, 3),
                    RB(R_GPAIO_INTR0_RAW, 3), RB(R_GPAIO_INTR0_STT, 3) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 3), RB(R_GPAIO_INTR1_CLR, 3),
                    RB(R_GPAIO_INTR1_RAW, 3), RB(R_GPAIO_INTR1_STT, 3) },
        },
    },

    {
        .name = "AIO4",
        .o = RB(R_GPJTAGMS_O, 9), .oe = RB(R_GPJTAGMS_OE, 9),
        .i = RB(R_GPJTAGMS_I, 9), .ie = RB(R_GPJTAGMS_IE, 9),
        .ode = RB(NO_REG, 9),
        .pu = RB(R_GPJTAGMS_PU, 9), .pd = RB(R_GPJTAGMS_PD, 9),
        .func = { RB(NO_REG, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9), RB(NO_REG, 9),
                  RB(NO_REG, 9) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 4), RB(R_GPAIO_INTR0_CLR, 4),
                    RB(R_GPAIO_INTR0_RAW, 4), RB(R_GPAIO_INTR0_STT, 4) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 4), RB(R_GPAIO_INTR1_CLR, 4),
                    RB(R_GPAIO_INTR1_RAW, 4), RB(R_GPAIO_INTR1_STT, 4) },
        },
    },

    {
        .name = "AIO5",
        .o = RB(R_GPJTAGMS_O, 10), .oe = RB(R_GPJTAGMS_OE, 10),
        .i = RB(R_GPJTAGMS_I, 10), .ie = RB(R_GPJTAGMS_IE, 10),
        .ode = RB(NO_REG, 10),
        .pu = RB(R_GPJTAGMS_PU, 10), .pd = RB(R_GPJTAGMS_PD, 10),
        .func = { RB(NO_REG, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10), RB(NO_REG, 10),
                  RB(NO_REG, 10) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 5), RB(R_GPAIO_INTR0_CLR, 5),
                    RB(R_GPAIO_INTR0_RAW, 5), RB(R_GPAIO_INTR0_STT, 5) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 5), RB(R_GPAIO_INTR1_CLR, 5),
                    RB(R_GPAIO_INTR1_RAW, 5), RB(R_GPAIO_INTR1_STT, 5) },
        },
    },

    {
        .name = "AIO6",
        .o = RB(R_GPJTAGMS_O, 11), .oe = RB(R_GPJTAGMS_OE, 11),
        .i = RB(R_GPJTAGMS_I, 11), .ie = RB(R_GPJTAGMS_IE, 11),
        .ode = RB(NO_REG, 11),
        .pu = RB(R_GPJTAGMS_PU, 11), .pd = RB(R_GPJTAGMS_PD, 11),
        .func = { RB(NO_REG, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11), RB(NO_REG, 11),
                  RB(NO_REG, 11) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 6), RB(R_GPAIO_INTR0_CLR, 6),
                    RB(R_GPAIO_INTR0_RAW, 6), RB(R_GPAIO_INTR0_STT, 6) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 6), RB(R_GPAIO_INTR1_CLR, 6),
                    RB(R_GPAIO_INTR1_RAW, 6), RB(R_GPAIO_INTR1_STT, 6) },
        },
    },

    {
        .name = "AIO7",
        .o = RB(R_GPJTAGMS_O, 12), .oe = RB(R_GPJTAGMS_OE, 12),
        .i = RB(R_GPJTAGMS_I, 12), .ie = RB(R_GPJTAGMS_IE, 12),
        .ode = RB(NO_REG, 12),
        .pu = RB(R_GPJTAGMS_PU, 12), .pd = RB(R_GPJTAGMS_PD, 12),
        .func = { RB(NO_REG, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12), RB(NO_REG, 12),
                  RB(NO_REG, 12) },
        .gpio_func = 0,
        .intr = {
            [0] = { RB(R_GPAIO_INTR0_MSK, 7), RB(R_GPAIO_INTR0_CLR, 7),
                    RB(R_GPAIO_INTR0_RAW, 7), RB(R_GPAIO_INTR0_STT, 7) },
            [1] = { RB(R_GPAIO_INTR1_MSK, 7), RB(R_GPAIO_INTR1_CLR, 7),
                    RB(R_GPAIO_INTR1_RAW, 7), RB(R_GPAIO_INTR1_STT, 7) },
        },
    },
};

QEMU_BUILD_BUG_ON(ARRAY_SIZE(ls_gpio_layouts) != LS_GPIO_NUM_PADS);

/* Register descriptors: read/write masks and access kind. */
enum {
    LS_REG_STORAGE,      /* plain RW storage */
    LS_REG_INPUT,        /* gp*_i: read-only, computed from pins */
    LS_REG_FUNC_EN,      /* function enable: write changes ownership */
    LS_REG_INTR_SEL,     /* gpio_intr_sel */
    LS_REG_INTR_MSK0,    /* bank 0 mask */
    LS_REG_INTR_CLR0,    /* bank 0 write-1-to-clear */
    LS_REG_INTR_RAW0,    /* bank 0 pre-mask status */
    LS_REG_INTR_STT0,    /* bank 0 post-mask status */
    LS_REG_INTR_MSK1,    /* bank 1 mask */
    LS_REG_INTR_CLR1,    /* bank 1 write-1-to-clear */
    LS_REG_INTR_RAW1,    /* bank 1 pre-mask status */
    LS_REG_INTR_STT1,    /* bank 1 post-mask status */
};

typedef struct LSGPIORegDesc {
    uint16_t offset;
    uint32_t wmask;
    uint32_t rmask;
    uint8_t kind;
} LSGPIORegDesc;

/*
 * Register descriptors.  wmask/rmask follow the Excel fields; bits
 * described as reserved are cleared from both masks.
 */
#define GPIO_REG(off, wm, rm, k) \
    { .offset = (off), .wmask = (wm), .rmask = (rm), .kind = (k) }

static const LSGPIORegDesc ls_gpio_regs[] = {
    /* Function enables */
    GPIO_REG(R_FUNC1_ABCD_EN, MASK32, MASK32, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_EFGH_EN, 0x0fffffffU, 0x0fffffffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_IJKL_EN, MASK32, MASK32, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_MNOP_EN, MASK32, MASK32, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_QRST_EN, MASK32, MASK32, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_UVWX_EN, MASK32, MASK32, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_YZEEFF_EN, 0x0dffff00U, 0x0dffff00U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_AABBCCDD_EN, 0x01ffffffU, 0x01ffffffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC1_JTAGMS_EN, 0x0000001fU, 0x0000001fU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_ABCD_EN, 0x003f0fffU, 0x003f0fffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_EFGH_EN, 0x07fc0cffU, 0x07fc0cffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_IJKL_EN, MASK32, MASK32, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_MNOP_EN, 0x00000fffU, 0x00000fffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_QRST_EN, 0xc0cf7ffdU, 0xc0cf7ffdU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_UVWX_EN, 0xfbffff00U, 0xfbffff00U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_YZEEFF_EN, 0x0fff7fffU, 0x0fff7fffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_AABBCCDD_EN, 0x000000fbU, 0x000000fbU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC2_JTAGMS_EN, 0x0000001fU, 0x0000001fU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_ABCD_EN, 0x3fffffffU, 0x3fffffffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_EFGH_EN, 0x03fc0000U, 0x03fc0000U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_IJKL_EN, MASK16, MASK16, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_MNOP_EN, 0x003fc010U, 0x003fc010U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_QRST_EN, 0, 0, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_UVWX_EN, MASK_HI16, MASK_HI16, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_YZEEFF_EN, 0x030000ffU, 0x030000ffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC3_AABBCCDD_EN, 0x0000007bU, 0x0000007bU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_ABCD_EN, 0x00fff0ffU, 0x00fff0ffU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_EFGH_EN, 0x0cfa0000U, 0x0cfa0000U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_IJKL_EN, 0, 0, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_MNOP_EN, 0xbfc00000U, 0xbfc00000U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_QRST_EN, 0x1d000000U, 0x1d000000U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_UVWX_EN, 0x00000003U, 0x00000003U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_YZEEFF_EN, 0, 0, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC4_AABBCCDD_EN, 0x00000060U, 0x00000060U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_ABCD_EN, 0xffffff3fU, 0xffffff3fU, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_EFGH_EN, 0x0c001300U, 0x0c001300U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_IJKL_EN, 0, 0, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_MNOP_EN, 0x40000000U, 0x40000000U, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_QRST_EN, 0, 0, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_UVWX_EN, 0, 0, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_YZEEFF_EN, 0, 0, LS_REG_FUNC_EN),
    GPIO_REG(R_FUNC5_AABBCCDD_EN, 0x000000c0U, 0x000000c0U, LS_REG_FUNC_EN),

    /* Output data */
    GPIO_REG(R_GPABCD_O, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_O, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_O, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_O, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_O, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_O, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_O, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_O, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_O, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Output enable */
    GPIO_REG(R_GPABCD_OE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_OE, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_OE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_OE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_OE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_OE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_OE, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_OE, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_OE, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Input data (read-only) */
    GPIO_REG(R_GPABCD_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPEFGH_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPIJKL_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPMNOP_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPQRST_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPUVWX_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPYZEEFF_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPAABBCCDD_I, 0, 0, LS_REG_INPUT),
    GPIO_REG(R_GPJTAGMS_I, 0, 0, LS_REG_INPUT),

    /* Input enable */
    GPIO_REG(R_GPABCD_IE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_IE, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_IE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_IE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_IE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_IE, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_IE, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_IE, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_IE, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Reserved ren */
    GPIO_REG(R_GPABCD_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_REN, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_REN, 0, 0, LS_REG_STORAGE),

    /* Open-drain enable */
    GPIO_REG(R_GPABCD_ODE, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_ODE, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_ODE, 0x00ffff00U, 0x00ffff00U, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_ODE, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_ODE, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_ODE, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_ODE, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_ODE, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_ODE, 0, 0, LS_REG_STORAGE),

    /* Pull-up */
    GPIO_REG(R_GPABCD_PU, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_PU, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPIL_PU, MASK16, MASK16, LS_REG_STORAGE),
    GPIO_REG(R_GPJ_PU, 0x000000ffU, 0x000000ffU, LS_REG_STORAGE),
    GPIO_REG(R_GPK_PU, 0x000000ffU, 0x000000ffU, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_PU, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_PU, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_PU, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_PU, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_PU, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_PU, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Pull-down */
    GPIO_REG(R_GPABCD_PD, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_PD, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_PD, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_PD, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_PD, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_PD, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_PD, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_PD, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_PD, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Drive strength ds0 */
    GPIO_REG(R_GPABCD_DS0, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_DS0, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_DS0, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_DS0, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_DS0, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_DS0, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_DS0, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_DS0, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_DS0, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Drive strength ds1 */
    GPIO_REG(R_GPABCD_DS1, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_DS1, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_DS1, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_DS1, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_DS1, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_DS1, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_DS1, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_DS1, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_DS1, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Drive strength ds2 */
    GPIO_REG(R_GPABCD_DS2, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_DS2, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_DS2, 0xff0000ffU, 0xff0000ffU, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_DS2, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_DS2, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_DS2, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_DS2, 0x0fff0000U, 0x0fff0000U, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_DS2, MASK16, MASK16, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_DS2, 0, 0, LS_REG_STORAGE),

    /* Drive strength ds3 */
    GPIO_REG(R_GPABCD_DS3, 0xffffff00U, 0xffffff00U, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_DS3, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_DS3, 0xff0000ffU, 0xff0000ffU, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_DS3, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_DS3, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_DS3, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_DS3, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_DS3, MASK16, MASK16, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_DS3, 0, 0, LS_REG_STORAGE),

    /* Schmitt trigger */
    GPIO_REG(R_GPABCD_ST, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_ST, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_ST, 0xff0000ffU, 0xff0000ffU, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_ST, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_ST, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_ST, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_ST, 0x0fffffffU, 0x0fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_ST, 0x01fcffffU, 0x01fcffffU, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_ST, 0x00001fffU, 0x00001fffU, LS_REG_STORAGE),

    /* Slew rate */
    GPIO_REG(R_GPABCD_SL, MASK_LO8, MASK_LO8, LS_REG_STORAGE),
    GPIO_REG(R_GPEFGH_SL, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPIJKL_SL, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPMNOP_SL, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPQRST_SL, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPUVWX_SL, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPYZEEFF_SL, 0x0fff0000U, 0x0fff0000U, LS_REG_STORAGE),
    GPIO_REG(R_GPAABBCCDD_SL, 0, 0, LS_REG_STORAGE),
    GPIO_REG(R_GPJTAGMS_SL, 0, 0, LS_REG_STORAGE),

    /* Crossbar and debug */
    GPIO_REG(R_MULTIPLEX_SEL, 0x7fffffffU, 0x7fffffffU, LS_REG_STORAGE),
    GPIO_REG(R_SIG_SEL, 0x000003ffU, 0x000003ffU, LS_REG_STORAGE),

    /* Interrupt output select */
    GPIO_REG(R_GPIO_INTR_SEL, 0x00000003U, 0x00000003U, LS_REG_INTR_SEL),

    /* Interrupt registers */
    GPIO_REG(R_GPAB_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPCD_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPEF_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPGH_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPIJ_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPKL_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPMN_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPOP_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPQR_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPST_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPUV_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPWX_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPYZ_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPEEFF_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPAABB_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPCCDD_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPJTAGMS_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPAIO_INTR0_MSK, MASK32, MASK32, LS_REG_INTR_MSK0),
    GPIO_REG(R_GPAB_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPCD_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPEF_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPGH_INTR0_CLR, 0x0f0fffffU, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPIJ_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPKL_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPMN_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPOP_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPQR_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPST_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPUV_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPWX_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPYZ_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPEEFF_INTR0_CLR, 0x0f0fffffU, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPAABB_INTR0_CLR, MASK32, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPCCDD_INTR0_CLR, 0x0101ffffU, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPJTAGMS_INTR0_CLR, 0x00001f1fU, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPAIO_INTR0_CLR, MASK16, 0, LS_REG_INTR_CLR0),
    GPIO_REG(R_GPAB_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPCD_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPEF_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPGH_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPIJ_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPKL_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPMN_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPOP_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPQR_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPST_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPUV_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPWX_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPYZ_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPEEFF_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPAABB_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPCCDD_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPJTAGMS_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPAIO_INTR0_RAW, 0, 0, LS_REG_INTR_RAW0),
    GPIO_REG(R_GPAB_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPCD_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPEF_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPGH_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPIJ_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPKL_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPMN_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPOP_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPQR_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPST_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPUV_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPWX_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPYZ_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPEEFF_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPAABB_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPCCDD_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPJTAGMS_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPAIO_INTR0_STT, 0, 0, LS_REG_INTR_STT0),
    GPIO_REG(R_GPAB_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPCD_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPEF_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPGH_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPIJ_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPKL_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPMN_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPOP_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPQR_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPST_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPUV_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPWX_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPYZ_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPEEFF_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPAABB_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPCCDD_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPJTAGMS_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPAIO_INTR1_MSK, MASK32, MASK32, LS_REG_INTR_MSK1),
    GPIO_REG(R_GPAB_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPCD_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPEF_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPGH_INTR1_CLR, 0x0f0fffffU, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPIJ_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPKL_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPMN_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPOP_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPQR_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPST_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPUV_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPWX_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPYZ_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPEEFF_INTR1_CLR, 0x0f0fffffU, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPAABB_INTR1_CLR, MASK32, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPCCDD_INTR1_CLR, 0x0101ffffU, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPJTAGMS_INTR1_CLR, 0x00001f1fU, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPAIO_INTR1_CLR, MASK16, 0, LS_REG_INTR_CLR1),
    GPIO_REG(R_GPAB_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPCD_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPEF_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPGH_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPIJ_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPKL_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPMN_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPOP_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPQR_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPST_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPUV_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPWX_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPYZ_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPEEFF_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPAABB_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPCCDD_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPJTAGMS_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPAIO_INTR1_RAW, 0, 0, LS_REG_INTR_RAW1),
    GPIO_REG(R_GPAB_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPCD_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPEF_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPGH_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPIJ_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPKL_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPMN_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPOP_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPQR_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPST_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPUV_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPWX_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPYZ_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPEEFF_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPAABB_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPCCDD_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPJTAGMS_INTR1_STT, 0, 0, LS_REG_INTR_STT1),
    GPIO_REG(R_GPAIO_INTR1_STT, 0, 0, LS_REG_INTR_STT1),

    /* Analog/EXTI/voltage/UART crossbar */
    GPIO_REG(R_GPEYZ_AE, 0x01ffffffU, 0x01ffffffU, LS_REG_STORAGE),
    GPIO_REG(R_APB_EXTI0_INTR, 0x0000000fU, 0x0000000fU, LS_REG_STORAGE),
    GPIO_REG(R_APB_EXTI1_INTR, 0x0000000fU, 0x0000000fU, LS_REG_STORAGE),
    GPIO_REG(R_APB_EXTI2_INTR, 0x0000000fU, 0x0000000fU, LS_REG_STORAGE),
    GPIO_REG(R_APB_EXTI3_INTR, 0x0000000fU, 0x0000000fU, LS_REG_STORAGE),
    GPIO_REG(R_GP_MD_LP_CTRL0, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_GP_MD_LP_CTRL1, 0x0000003fU, 0x0000003fU, LS_REG_STORAGE),
    GPIO_REG(R_UART03_RX_MULTIPLEX_SEL, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_UART47_RX_MULTIPLEX_SEL, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_UART811_RX_MULTIPLEX_SEL, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_UART12_RX_MULTIPLEX_SEL, MASK_LO8, MASK_LO8, LS_REG_STORAGE),
    GPIO_REG(R_UART03_TX_MULTIPLEX_SEL, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_UART47_TX_MULTIPLEX_SEL, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_UART811_TX_MULTIPLEX_SEL, MASK32, MASK32, LS_REG_STORAGE),
    GPIO_REG(R_UART1231_TX_MULTIPLEX_SEL, MASK16, MASK16, LS_REG_STORAGE),
};


#endif /* HW_GPIO_LINKEDSEMI_GPIO_LAYOUTS_H */

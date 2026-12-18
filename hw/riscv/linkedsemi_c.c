/*
 * RISCV inkedsemi_c System emulation.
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
#include "qemu/units.h"
#include "qapi/error.h"
#include "qapi/visitor.h"
#include "qemu/guest-random.h"
#include "target/riscv/cpu.h"
#include "hw/sysbus.h"
#include "sysemu/sysemu.h"
#include "hw/boards.h"
#include "exec/address-spaces.h"
#include "qemu/error-report.h"
#include "hw/riscv/riscv_hart.h"
#include "hw/intc/sifive_plic.h"
#include "hw/misc/sifive_test.h"
#include "hw/intc/riscv_aclint.h"
#include "hw/char/csky_uart.h"
#include "hw/net/linkedsemi_dwmac.h"
#include "hw/ssi/dwc_ssi.h"
#include "hw/i2c/linkedsemi_i2c.h"
#include "hw/i3c/linkedsemi_i3c.h"
#include "hw/adc/linkedsemi_adc.h"
#include "hw/misc/linkedsemi_jtagm.h"
#include "hw/misc/jtag_tap.h"
#include "hw/gpio/linkedsemi_gpio.h"
#include "hw/rtc/linkedsemi_rtc.h"
#include "hw/watchdog/linkedsemi_wdt.h"
#include "hw/misc/linkedsemi_fanpwm.h"
#include "hw/misc/linkedsemi_fantach.h"
#include "hw/misc/linkedsemi_trng.h"
#include "hw/misc/linkedsemi_otbn.h"
#include "hw/usb/hcd-xhci-sysbus.h"
#include "hw/usb/linkedsemi_vusb.h"
#include "hw/gpio/linkedsemi_sgpio.h"
#include "hw/gpio/linkedsemi_sgpio_monitor.h"
#include "hw/sd/sdhci.h"
#include "hw/sd/sd.h"
#include "hw/dma/dma-hs.h"
#include "hw/misc/unimp.h"
#include "sysemu/blockdev.h"
#include "sysemu/block-backend.h"
#include "hw/riscv/boot.h"
#include "hw/riscv/linkedsemi_c.h"
#include "sysemu/device_tree.h"

#define HI_CELL(cell)  ((uint64_t)cell >> 32)
#define LOW_CELL(cell) ((uint64_t)cell & UINT32_MAX)

#define LINKEDSEMI_C_RGMII0_IRQ 101
#define LINKEDSEMI_C_SGMII0_IRQ 13
#define LINKEDSEMI_C_AHB_DMA_IRQ 47
#define LINKEDSEMI_C_AXI_DMA_IRQ 50
#define LINKEDSEMI_C_UART12_IRQ 71
#define LINKEDSEMI_C_EMMC_IRQ 60
#define LINKEDSEMI_C_RTC_IRQ 116
#define LINKEDSEMI_C_WDT0_IRQ 2
#define LINKEDSEMI_C_WDT7_IRQ 111
#define LINKEDSEMI_C_USB2_00_IRQ 67
#define LINKEDSEMI_C_USB2_01_IRQ 66
#define LINKEDSEMI_C_USB3_00_IRQ 65
#define LINKEDSEMI_C_USB3_01_IRQ 64
#define LINKEDSEMI_C_PWM_IRQ 129
#define LINKEDSEMI_C_CAP_IRQ 130
/* C908 PLIC interrupt numbers. */
#define LINKEDSEMI_C_ADC0_IRQ 141
#define LINKEDSEMI_C_ADC1_IRQ 168
#define LINKEDSEMI_C_ADC2_IRQ 182
#define LINKEDSEMI_C_JTAGM0_IRQ 132
#define LINKEDSEMI_C_JTAGM1_IRQ 131
#define LINKEDSEMI_C_VUSB0_IRQ 179
#define LINKEDSEMI_C_VUSB1_IRQ 178
#define LINKEDSEMI_C_SD0_IRQ 56
#define LINKEDSEMI_C_TRNG_IRQ 142
#define LINKEDSEMI_C_OTBN_IRQ 138
#define LINKEDSEMI_C_SGPIO_MST0_IRQ 7
#define LINKEDSEMI_C_SGPIO_MST1_IRQ 6
#define LINKEDSEMI_C_SGPIO_MON0_IRQ 8
#define LINKEDSEMI_C_SGPIO_MON1_IRQ 174
#define LINKEDSEMI_C_GPIO0_EXT0_IRQ 140
#define LINKEDSEMI_C_GPIO0_EXT1_IRQ 139

/*
 * The four USB controllers are Synopsys DWC_usb3 cores driven through QEMU's
 * generic xHCI model (UM 3.34 for the USB 2.0-only pair, 3.35 for the USB 3.0
 * pair).  The register file of one core is 64 KiB: the standard xHCI blocks in
 * the low 16 KiB and the Synopsys global block from 0xC100 on.  The vendor DTS
 * describes exactly that size ("xhci0: usb@94000000 { reg = <0x0 0x94000000
 * 0x0 0x10000>; }"), so advertise 64 KiB instead of the full AXI window.
 */
#define LINKEDSEMI_C_USB_REG_SIZE (64 * KiB)

/*
 * The SoC integrates a Synopsys DWC_mshc (SDHCI v4.20).  QEMU's generic
 * SDHCI model implements the SDHCI v2/v3 register set, which is the mode the
 * core boots in (HOST_CTRL2.VERSION4 is clear out of reset).  Advertise the
 * v3 feature set the model supports plus an 8-bit embedded bus, matching the
 * eMMC wiring of the board DTS.  64-bit v4/DMA, UHS-II and ADMA3 are left
 * out because the model does not implement them.
 */
#define LINKEDSEMI_C_EMMC_CAPAB (0x057834b4ULL | (1ULL << 18))
/*
 * CAPABILITIES1/2 (0x40/0x44) of the SD slot instance, UM V0.6 §3.40.2.28-29
 * see docs/system/riscv/cmu910-sd.md for the field breakdown.
 *
 * Manual CAPABILITIES1 = 0x2769_0a8a: removable slot (SLOT_TYPE 0), 3.3/3.0/1.8
 * V, SDMA, high speed, ADMA2, max block 1024 B, base clock 0x0a and timeout
 * clock 0x0a.  Bit 29 (ASYNC_INT) is cleared here because QEMU's sdhci has no
 * asynchronous interrupt support - sdhci_check_capareg() itself reports it as
 * unsupported - and advertising it would invite the guest to use a pin that
 * does not exist.
 *
 * The upper half is left zero: CAPABILITIES2 claims SDR50/SDR104/DDR50/ADMA3,
 * none of which QEMU implements.  With them cleared the guest settles on
 * 4-bit high speed, which the model does support.
 */
#define LINKEDSEMI_C_SD0_CAPAB  0x07690a8aULL

enum {
    /* Sources 1..240, matching riscv,ndev = <240> in the board DTS */
    LINKEDSEMI_C_PLIC_NUM_SOURCES = 241,
    /* 3 priority bits, so the highest priority value is 7 */
    LINKEDSEMI_C_PLIC_NUM_PRIORITIES = 7,
    LINKEDSEMI_C_PLIC_PRIORITY_BASE = 0x0,
    LINKEDSEMI_C_PLIC_PENDING_BASE = 0x1000,
    LINKEDSEMI_C_PLIC_ENABLE_BASE = 0x2000,
    LINKEDSEMI_C_PLIC_ENABLE_STRIDE = 0x80,
    LINKEDSEMI_C_PLIC_CONTEXT_BASE = 0x200000,
    LINKEDSEMI_C_PLIC_CONTEXT_STRIDE = 0x1000,
};

#define LS_DRAM_ADDR      0x00c0000000UL
#define LS_FW_ADDR        LS_DRAM_ADDR
#define LS_KERNEL_ADDR    (LS_FW_ADDR + 0x00400000UL)
#define ROOTFS_ADDR       (LS_FW_ADDR + 0x04000000UL)
#define LS_FDT_ADDR       (LS_KERNEL_ADDR - 0x00100000UL)
#define LS_ZSB_ADDR       (LS_KERNEL_ADDR - 0x00008000UL)
#define LS_FLAG_ADDR      (LS_KERNEL_ADDR - 0x100UL)

/*
 * The RGMII0 and SGMII0 controllers are instances of the same DWMAC IP; only
 * their address window, IRQ and PHY mode differ.
 */
typedef struct LinkedsemiCGmac {
    int memmap_idx;
    int irq;
    const char *phy_mode;
    const char *alias;
} LinkedsemiCGmac;

static const LinkedsemiCGmac linkedsemi_c_gmacs[] = {
    { LINKEDSEMI_C_RGMII0, LINKEDSEMI_C_RGMII0_IRQ, "rgmii", "rgmii0" },
    { LINKEDSEMI_C_SGMII0, LINKEDSEMI_C_SGMII0_IRQ, "sgmii", "sgmii0" },
};

/*
 * DWC SSI controller instances.
 *
 * This table describes the SoC side only: address, IRQ, chip-select count
 * and the compatible pair (Linux matches the linkedsemi name, U-Boot only
 * the snps one).  Board devices (the boot flash on fwqspi CS0 and the
 * spidev placeholders on spi0..spi2) are described separately by
 * create_fdt_spi_board_clients() and instantiated explicitly below, as
 * other machines do in their board init code.
 *
 * Addresses, IRQs and chip-select counts come from ls2010-common.dtsi.
 */
/* Linux matches the linkedsemi name, U-Boot only knows the snps one */
static const char * const fwspi_compat[] = {
    "linkedsemi,dwc-ssi-1.01a", "snps,dwc-ssi-1.01a",
};

static const char * const spi_compat[] = {
    "linkedsemi,dw-apb-ssi", "snps,dw-apb-ssi",
};

typedef struct LinkedsemiCSpi {
    int memmap_idx;
    int irq;
    uint32_t num_cs;
    const char * const *compatible;
    int num_compatible;
    /* spi-max-frequency advertised in the FDT, 0 to omit */
    uint32_t max_freq;
} LinkedsemiCSpi;

static const LinkedsemiCSpi linkedsemi_c_spis[] = {
    { LINKEDSEMI_C_FWSPI, 44, 3, fwspi_compat,
      ARRAY_SIZE(fwspi_compat), 12500000 },
    { LINKEDSEMI_C_SPI0, 5, 3, spi_compat, ARRAY_SIZE(spi_compat), 0 },
    { LINKEDSEMI_C_SPI1, 4, 3, spi_compat, ARRAY_SIZE(spi_compat), 0 },
    { LINKEDSEMI_C_SPI2, 3, 2, spi_compat, ARRAY_SIZE(spi_compat), 0 },
};

/*
 * I2C controller instances.
 *
 * The SoC has sixteen identical Linkedsemi I2C cores.  i2c0..i2c11 live in
 * the cpu0_sys block at 0x96002000 + 0x1000 * n (PLIC 83 down to 72), while
 * i2c12..i2c15 live in the periph block at 0x42008000 + 0x1000 * n (PLIC 41
 * down to 38).  The IRQs and addresses come from ls2010-common.dtsi.
 */
static const struct {
    int memmap_idx;
    int irq;
} linkedsemi_c_i2cs[] = {
    { LINKEDSEMI_C_I2C0,  83 },
    { LINKEDSEMI_C_I2C1,  82 },
    { LINKEDSEMI_C_I2C2,  81 },
    { LINKEDSEMI_C_I2C3,  80 },
    { LINKEDSEMI_C_I2C4,  79 },
    { LINKEDSEMI_C_I2C5,  78 },
    { LINKEDSEMI_C_I2C6,  77 },
    { LINKEDSEMI_C_I2C7,  76 },
    { LINKEDSEMI_C_I2C8,  75 },
    { LINKEDSEMI_C_I2C9,  74 },
    { LINKEDSEMI_C_I2C10, 73 },
    { LINKEDSEMI_C_I2C11, 72 },
    { LINKEDSEMI_C_I2C12, 41 },
    { LINKEDSEMI_C_I2C13, 40 },
    { LINKEDSEMI_C_I2C14, 39 },
    { LINKEDSEMI_C_I2C15, 38 },
};

/*
 * I3C controller instances.
 *
 * Sixteen identical Linkedsemi I3C cores: i3c0..i3c7 at 0x1304000 +
 * 0x1000 * n (PLIC 37 down to 30) and i3c8..i3c15 at 0x42000000 +
 * 0x1000 * n (PLIC 29 down to 22), per ls2010-common.dtsi.
 */
static const struct {
    int memmap_idx;
    int irq;
} linkedsemi_c_i3cs[] = {
    { LINKEDSEMI_C_I3C0,  37 },
    { LINKEDSEMI_C_I3C1,  36 },
    { LINKEDSEMI_C_I3C2,  35 },
    { LINKEDSEMI_C_I3C3,  34 },
    { LINKEDSEMI_C_I3C4,  33 },
    { LINKEDSEMI_C_I3C5,  32 },
    { LINKEDSEMI_C_I3C6,  31 },
    { LINKEDSEMI_C_I3C7,  30 },
    { LINKEDSEMI_C_I3C8,  29 },
    { LINKEDSEMI_C_I3C9,  28 },
    { LINKEDSEMI_C_I3C10, 27 },
    { LINKEDSEMI_C_I3C11, 26 },
    { LINKEDSEMI_C_I3C12, 25 },
    { LINKEDSEMI_C_I3C13, 24 },
    { LINKEDSEMI_C_I3C14, 23 },
    { LINKEDSEMI_C_I3C15, 22 },
};

/*
 * Unimplemented SoC devices: every /soc node with a reg region in the
 * board DTS, enabled or not, that this machine does not model.  Stubbing
 * their windows keeps guest probes inside a decoded MemoryRegion (logged
 * as unimplemented) instead of falling through to unassigned memory.
 *
 * Deliberately not listed:
 *  - mailbox@602000 and the KCS/VUART/PCC windows at 0x603000: they lie
 *    inside the SRAM2 RAM region 0x600000-0x6fffff modelled by this
 *    machine;
 *  - the pcie0_ep "xhci_hc" window at 0x94000000: already owned by the
 *    USB3 controller model.
 */
static const struct {
    const char *name;
    hwaddr base;
    hwaddr size;
} linkedsemi_c_unimplemented[] = {
    { "ls2010.cpu0-sys",      0x0001300000, 0x1000 },
    { "ls2010.peci0",         0x0001302000, 0x1000 },
    { "ls2010.peci1",         0x000130e000, 0x1000 },
    { "ls2010.otp",           0x01116000, 0x2000 },
    { "ls2010.ltpi0",         0x42106000, 0x1000 },
    { "ls2010.ltpi1",         0x42107000, 0x1000 },
    { "ls2010.cpu1-sys",      0x60500000, 0x1000 },
    { "ls2010.periph-sys",    0x96000000, 0x1000 },
    { "ls2010.pipe-sys",      0x90928000, 0x1000 },
    { "ls2010.aon-sys",       0xa0001000, 0x100 },
    { "ls2010.ddr-clk",       0xa4020000, 0x1000 },
    /* pcie0_ep windows from the board DTS */
    { "ls2010.pcie0-ep.dbi",  0x90000000, 0x100000 },
    { "ls2010.pcie0-ep.dbi2", 0x90100000, 0x100000 },
    { "ls2010.pcie0-ep.atu",  0x90300000, 0x4000 },
    { "ls2010.pcie0-ep.dma",  0x90380000, 0x2000 },
    { "ls2010.pcie0-ep.mem",  0x70000000, 0x10000000 },
    { "ls2010.pcie0-ep.vpn",  0x90900000, 0x10000 },
};

typedef struct RISCVLinkedsemiCState {
    /*< private >*/
    MachineState parent;

    /*< public >*/
    RISCVHartArrayState soc;
    DeviceState *gmacs[ARRAY_SIZE(linkedsemi_c_gmacs)];
    DeviceState *gpio0;
    int fdt_size;
    /* Size of each eMMC boot partition, 0 when they are not emulated */
    uint64_t emmc_boot_partition_size;
} RISCVLinkedsemiCState;

#define TYPE_LINKEDSEMI_C_MACHINE MACHINE_TYPE_NAME("linkedsemi_c")
DECLARE_INSTANCE_CHECKER(RISCVLinkedsemiCState, RISCV_LINKEDSEMI_C_MACHINE,
                         TYPE_LINKEDSEMI_C_MACHINE)

const MemMapEntry linkedsemi_c_memmap[] = {
    [LINKEDSEMI_C_SRAM0]        = { 0x0000500000,    1 * MiB },
    [LINKEDSEMI_C_DRAM]         = { LS_DRAM_ADDR,    0 },
    [LINKEDSEMI_C_PLIC]         = { 0x4000000000,    64 * MiB },
    [LINKEDSEMI_C_CLINT]        = { 0x4004000000,    64 * KiB },
    [LINKEDSEMI_C_UART12]       = { 0x009600e000,    4 * KiB },
    [LINKEDSEMI_C_FWSPI]        = { 0x0061000000,    64 * KiB },
    [LINKEDSEMI_C_SPI0]         = { 0x0062000000,    64 * KiB },
    [LINKEDSEMI_C_SPI1]         = { 0x0063000000,    64 * KiB },
    [LINKEDSEMI_C_SPI2]         = { 0x0064000000,    64 * KiB },
    [LINKEDSEMI_C_AHB_DMA]      = { 0x0001200000,    16 * KiB },
    [LINKEDSEMI_C_SD0]          = { 0x0001204000,    16 * KiB },
    [LINKEDSEMI_C_AXI_DMA]      = { 0x0065100000,    16 * KiB },
    /*
     * cpu0_sys is not modelled either, but it is where the OTBN driver reads
     * its clock gates and the EDN/OTP seed handshake, so its base has to be
     * published in the device tree ("linkedsemi,sysc-base").  Keep the entry
     * so the device tree node and the stubbed window cannot disagree.
     */
    [LINKEDSEMI_C_CPU0_SYSCON]  = { 0x0001300000,    4 * KiB },
    /*
    [LINKEDSEMI_C_CPU1_SYSCON]  = { 0x0060500000,    4 * KiB },
    [LINKEDSEMI_C_PIPE_SYSCON]  = { 0x0090928000,    4 * KiB },
    [LINKEDSEMI_C_PCIE0_EP]     = { 0x0090000000,    4 * KiB },
    */
    /* Using the simulation2 for exit qemu */
    [LINKEDSEMI_C_TEST]         = { 0x004c000000,    4 * KiB },
    [LINKEDSEMI_C_RGMII0]       = { 0x0095000000,    16 * KiB },
    [LINKEDSEMI_C_SGMII0]       = { 0x0065000000,    64 * KiB },
    [LINKEDSEMI_C_ROM]          = { 0x0000400000,    1 * MiB },
    [LINKEDSEMI_C_SRAM2]        = { 0x0000600000,    1 * MiB },
    [LINKEDSEMI_C_AXI2SRAM]     = { 0x00B0000000,    128 * MiB },
    [LINKEDSEMI_C_I2C0]         = { 0x0096002000,    4 * KiB },
    [LINKEDSEMI_C_I2C1]         = { 0x0096003000,    4 * KiB },
    [LINKEDSEMI_C_I2C2]         = { 0x0096004000,    4 * KiB },
    [LINKEDSEMI_C_I2C3]         = { 0x0096005000,    4 * KiB },
    [LINKEDSEMI_C_I2C4]         = { 0x0096006000,    4 * KiB },
    [LINKEDSEMI_C_I2C5]         = { 0x0096007000,    4 * KiB },
    [LINKEDSEMI_C_I2C6]         = { 0x0096008000,    4 * KiB },
    [LINKEDSEMI_C_I2C7]         = { 0x0096009000,    4 * KiB },
    [LINKEDSEMI_C_I2C8]         = { 0x009600a000,    4 * KiB },
    [LINKEDSEMI_C_I2C9]         = { 0x009600b000,    4 * KiB },
    [LINKEDSEMI_C_I2C10]        = { 0x009600c000,    4 * KiB },
    [LINKEDSEMI_C_I2C11]        = { 0x009600d000,    4 * KiB },
    [LINKEDSEMI_C_I2C12]        = { 0x0042008000,    4 * KiB },
    [LINKEDSEMI_C_I2C13]        = { 0x0042009000,    4 * KiB },
    [LINKEDSEMI_C_I2C14]        = { 0x004200a000,    4 * KiB },
    [LINKEDSEMI_C_I2C15]        = { 0x004200b000,    4 * KiB },
    [LINKEDSEMI_C_I3C0]         = { 0x0001304000,    4 * KiB },
    [LINKEDSEMI_C_I3C1]         = { 0x0001305000,    4 * KiB },
    [LINKEDSEMI_C_I3C2]         = { 0x0001306000,    4 * KiB },
    [LINKEDSEMI_C_I3C3]         = { 0x0001307000,    4 * KiB },
    [LINKEDSEMI_C_I3C4]         = { 0x0001308000,    4 * KiB },
    [LINKEDSEMI_C_I3C5]         = { 0x0001309000,    4 * KiB },
    [LINKEDSEMI_C_I3C6]         = { 0x000130a000,    4 * KiB },
    [LINKEDSEMI_C_I3C7]         = { 0x000130b000,    4 * KiB },
    [LINKEDSEMI_C_I3C8]         = { 0x0042000000,    4 * KiB },
    [LINKEDSEMI_C_I3C9]         = { 0x0042001000,    4 * KiB },
    [LINKEDSEMI_C_I3C10]        = { 0x0042002000,    4 * KiB },
    [LINKEDSEMI_C_I3C11]        = { 0x0042003000,    4 * KiB },
    [LINKEDSEMI_C_I3C12]        = { 0x0042004000,    4 * KiB },
    [LINKEDSEMI_C_I3C13]        = { 0x0042005000,    4 * KiB },
    [LINKEDSEMI_C_I3C14]        = { 0x0042006000,    4 * KiB },
    [LINKEDSEMI_C_I3C15]        = { 0x0042007000,    4 * KiB },
    [LINKEDSEMI_C_EMMC]         = { 0x0092000000,    16 * KiB },
    [LINKEDSEMI_C_RTC]          = { 0x0042126000,    4 * KiB },
    [LINKEDSEMI_C_PWM]          = { 0x0042120000,    4 * KiB },
    [LINKEDSEMI_C_CAP]          = { 0x0042121000,    4 * KiB },
    [LINKEDSEMI_C_ADC0]         = { 0x006050B000,    256 },
    [LINKEDSEMI_C_ADC1]         = { 0x006050C000,    256 },
    [LINKEDSEMI_C_ADC2]         = { 0x006050D000,    256 },
    [LINKEDSEMI_C_JTAGM0]       = { 0x000130C000,    4 * KiB },
    [LINKEDSEMI_C_JTAGM1]       = { 0x0042104000,    4 * KiB },
    [LINKEDSEMI_C_GPIO0]        = { 0x00000000A0003000, 4 * KiB },
    [LINKEDSEMI_C_WDT0]         = { 0x0001301000,    4 * KiB },
    [LINKEDSEMI_C_WDT7]         = { 0x006050F000,    4 * KiB },
    [LINKEDSEMI_C_USB3_00]      = { 0x0094000000,    1 * MiB },
    [LINKEDSEMI_C_USB3_01]      = { 0x0094100000,    1 * MiB },
    [LINKEDSEMI_C_USB2_00]      = { 0x0094200000,    512 * KiB },
    [LINKEDSEMI_C_USB2_01]      = { 0x0094280000,    512 * KiB },
    [LINKEDSEMI_C_VUSB0]        = { 0x0096012000,    4 * KiB },
    [LINKEDSEMI_C_VUSB1]        = { 0x0096013000,    4 * KiB },
    [LINKEDSEMI_C_SGPIO_MST0]   = { 0x004200C000,    4 * KiB },
    [LINKEDSEMI_C_SGPIO_MST1]   = { 0x004200D000,    4 * KiB },
    [LINKEDSEMI_C_OTBN]         = { 0x0001100000,   64 * KiB },
    [LINKEDSEMI_C_TRNG]         = { 0x0001112000,    4 * KiB },
    [LINKEDSEMI_C_SGPIO_MON0]   = { 0x0042128000,    4 * KiB },
    [LINKEDSEMI_C_SGPIO_MON1]   = { 0x004212C000,    4 * KiB },
};

/*
 * Watchdog instances modelled on this machine (same IP, different domains).
 *
 * WDT0 is cpu0_sys' own watchdog; WDT7 is the one that monitors the C908
 * core (wdt7_c908_rst_n, UM 3.1.11.137).  The remaining six live in
 * subsystems that this machine does not model yet (see the WDT chapter in
 * docs/system/riscv/cmu910.rst).
 */
static const struct {
    int memmap_idx;
    int irq;
} linkedsemi_c_wdts[] = {
    { LINKEDSEMI_C_WDT0, LINKEDSEMI_C_WDT0_IRQ },
    { LINKEDSEMI_C_WDT7, LINKEDSEMI_C_WDT7_IRQ },
};

/*
 * USB host controllers modelled on this machine.
 *
 * Four DWC_usb3 cores in two flavours:
 *
 *  - usb300/usb301 are the USB 3.0 pair: one SuperSpeed port on PIPE3 plus one
 *    U2 port (UM 3.35, HCSPARAMS1.MAXPORTS = 2 and GHWPARAMS3.SSPHY_INTERFACE
 *    = 1 on p.4187).  The vendor DTS only describes usb300 ("xhci0", IRQ 65).
 *  - usb200/usb201 are USB 2.0-only: one U2 port and no SS port (UM 3.34,
 *    "in USB 2.0-only mode the host_num_u3_port signal is zero", p.4024).
 *
 * u2_ports/u3_ports are the xHCI p2/p3 properties, not the datasheet values;
 * see linkedsemi_c_usb_create() for why they differ.
 */
static const struct {
    int memmap_idx;
    int irq;
    int u2_ports;
    int u3_ports;
} linkedsemi_c_usbs[] = {
    { LINKEDSEMI_C_USB3_00, LINKEDSEMI_C_USB3_00_IRQ, 2, 1 },
    { LINKEDSEMI_C_USB3_01, LINKEDSEMI_C_USB3_01_IRQ, 2, 1 },
    { LINKEDSEMI_C_USB2_00, LINKEDSEMI_C_USB2_00_IRQ, 2, 0 },
    { LINKEDSEMI_C_USB2_01, LINKEDSEMI_C_USB2_01_IRQ, 2, 0 },
};

/*
 * Virtual_USB instances modelled on this machine.
 *
 * This block is not a USB controller: the xHCI engine lives in the vendor's
 * software driver (drivers/usb/gadget/udc/pcie_vusb/) and the 4 KiB window is
 * only the register mail box between that engine and the host on the other
 * side of PCIe.  Both instances are modelled, see hw/usb/linkedsemi_vusb.c.
 */
static const struct {
    int memmap_idx;
    int irq;
} linkedsemi_c_vusbs[] = {
    { LINKEDSEMI_C_VUSB0, LINKEDSEMI_C_VUSB0_IRQ },
    { LINKEDSEMI_C_VUSB1, LINKEDSEMI_C_VUSB1_IRQ },
};

/*
 * SGPIO masters and the monitor that snoops each of them (UM V0.6 §3.42 and
 * §3.43).
 *
 * Two identical masters, each driving 8 groups of 32 serial lanes (256 in +
 * 256 out).  The block only shifts frames to/from external 74LV165/74LV595
 * chains; hw/gpio/linkedsemi_sgpio.c models the register file and the pin
 * state, not the shift timing.
 *
 * Each master is paired with one passive monitor (`0x4212_8000` /
 * `0x4212_C000`, IRQ 8 / 174) that records 32 drives x 3 bit per direction
 * out of the master's first three groups; see
 * hw/gpio/linkedsemi_sgpio_monitor.c.
 */
static const struct {
    int memmap_idx;
    int irq;
    int mon_memmap_idx;
    int mon_irq;
} linkedsemi_c_sgpios[] = {
    { LINKEDSEMI_C_SGPIO_MST0, LINKEDSEMI_C_SGPIO_MST0_IRQ,
      LINKEDSEMI_C_SGPIO_MON0, LINKEDSEMI_C_SGPIO_MON0_IRQ },
    { LINKEDSEMI_C_SGPIO_MST1, LINKEDSEMI_C_SGPIO_MST1_IRQ,
      LINKEDSEMI_C_SGPIO_MON1, LINKEDSEMI_C_SGPIO_MON1_IRQ },
};

/* Three identical ADCv2 controllers, one PLIC line each. */
static const struct {
    int memmap_idx;
    int irq;
} linkedsemi_c_adcs[] = {
    { LINKEDSEMI_C_ADC0, LINKEDSEMI_C_ADC0_IRQ },
    { LINKEDSEMI_C_ADC1, LINKEDSEMI_C_ADC1_IRQ },
    { LINKEDSEMI_C_ADC2, LINKEDSEMI_C_ADC2_IRQ },
};

/*
 * Two JTAG master controllers (UM V0.5 chapter 3.23 and memory map):
 * jtagm0 at 0x0130_C000 (c908 IRQ 132) and jtagm1 at 0x4210_4000
 * (c908 IRQ 131).  Each master gets a private TAP peer.
 */
static const struct {
    int memmap_idx;
    int irq;
} linkedsemi_c_jtagms[] = {
    { LINKEDSEMI_C_JTAGM0, LINKEDSEMI_C_JTAGM0_IRQ },
    { LINKEDSEMI_C_JTAGM1, LINKEDSEMI_C_JTAGM1_IRQ },
};

static void create_fdt_root(void *fdt)
{
    qemu_fdt_setprop_cell(fdt, "/", "#size-cells", 0x2);
    qemu_fdt_setprop_cell(fdt, "/", "#address-cells", 0x2);
    qemu_fdt_setprop_string(fdt, "/", "compatible", "linkedsemi,linkedsemi_c");

    qemu_fdt_add_subnode(fdt, "/aliases");

    qemu_fdt_add_subnode(fdt, "/soc");
    qemu_fdt_setprop(fdt, "/soc", "ranges", NULL, 0);
    qemu_fdt_setprop_string(fdt, "/soc", "compatible", "simple-bus");
    qemu_fdt_setprop_cell(fdt, "/soc", "#size-cells", 0x2);
    qemu_fdt_setprop_cell(fdt, "/soc", "#address-cells", 0x2);
}

static void create_fdt_memory(void *fdt, const struct MemMapEntry *mmap,
                              uint64_t mem_size)
{
    char *nodename = g_strdup_printf("/memory@%lx",
                                     (long)mmap[LINKEDSEMI_C_DRAM].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           mmap[LINKEDSEMI_C_DRAM].base >> 32,
                           mmap[LINKEDSEMI_C_DRAM].base,
                           mem_size >> 32,
                           mem_size);
    qemu_fdt_setprop_string(fdt, nodename, "device_type", "memory");
    g_free(nodename);
}

static void create_fdt_cpus(void *fdt, RISCVLinkedsemiCState *s,
                            uint32_t *intc_phandles, uint32_t *phandle)
{
    bool is_32_bit = riscv_is_32bit(&s->soc);
    int cpu;

    qemu_fdt_add_subnode(fdt, "/cpus");
    qemu_fdt_setprop_cell(fdt, "/cpus", "timebase-frequency",
                          LINKEDSEMI_C_ACLINT_DEFAULT_TIMEBASE_FREQ);
    qemu_fdt_setprop_cell(fdt, "/cpus", "#size-cells", 0x0);
    qemu_fdt_setprop_cell(fdt, "/cpus", "#address-cells", 0x1);

    for (cpu = s->soc.num_harts - 1; cpu >= 0; cpu--) {
        RISCVCPU *cpu_ptr = &s->soc.harts[cpu];
        uint32_t intc_phandle = (*phandle)++;
        char *intc = g_strdup_printf("/cpus/cpu@%d/interrupt-controller", cpu);
        g_autofree char *isa = riscv_isa_string(&s->soc.harts[cpu]);
        char *nodename;
        intc_phandles[cpu] = intc_phandle;

        nodename = g_strdup_printf("/cpus/cpu@%d", cpu);
        qemu_fdt_add_subnode(fdt, nodename);

        /* Auto-detect MMU type from CPU configuration */
        if (cpu_ptr->cfg.satp_mode.supported != 0) {
            uint8_t satp_mode_max =
                satp_mode_max_from_map(cpu_ptr->cfg.satp_mode.map);
            g_autofree char *sv_name = g_strdup_printf("riscv,%s",
                satp_mode_str(satp_mode_max, is_32_bit));
            qemu_fdt_setprop_string(fdt, nodename, "mmu-type", sv_name);
        } else {
            qemu_fdt_setprop_string(fdt, nodename, "mmu-type", "riscv,sv39");
        }

        qemu_fdt_setprop_string(fdt, nodename, "riscv,isa", isa);

        if (cpu_ptr->cfg.ext_zicbom) {
            qemu_fdt_setprop_cell(fdt, nodename, "riscv,cbom-block-size",
                                  cpu_ptr->cfg.cbom_blocksize);
        }
        if (cpu_ptr->cfg.ext_zicboz) {
            qemu_fdt_setprop_cell(fdt, nodename, "riscv,cboz-block-size",
                                  cpu_ptr->cfg.cboz_blocksize);
        }
        if (cpu_ptr->cfg.ext_zicbop) {
            qemu_fdt_setprop_cell(fdt, nodename, "riscv,cbop-block-size",
                                  cpu_ptr->cfg.cbop_blocksize);
        }

        qemu_fdt_setprop_string(fdt, nodename, "compatible", "riscv");
        qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
        qemu_fdt_setprop_cell(fdt, nodename, "reg", cpu);
        qemu_fdt_setprop_string(fdt, nodename, "device_type", "cpu");
        qemu_fdt_add_subnode(fdt, intc);
        qemu_fdt_setprop_string(fdt, intc, "compatible", "riscv,cpu-intc");
        qemu_fdt_setprop(fdt, intc, "interrupt-controller", NULL, 0);
        qemu_fdt_setprop_cell(fdt, intc, "#interrupt-cells", 1);
        qemu_fdt_setprop_cell(fdt, intc, "phandle", intc_phandle);
        g_free(intc);
        g_free(nodename);
    }
}

static uint32_t create_fdt_plic(void *fdt, const struct MemMapEntry *mmap,
                                int num_harts, const uint32_t *intc_phandles,
                                uint32_t *phandle)
{
    uint32_t *cells = g_new0(uint32_t, num_harts * 4);
    uint32_t plic_phandle = (*phandle)++;
    char *nodename;
    int cpu;

    for (cpu = 0; cpu < num_harts; cpu++) {
        cells[cpu * 4 + 0] = cpu_to_be32(intc_phandles[cpu]);
        /* The board DTS marks the M-mode context with 0xffffffff */
        cells[cpu * 4 + 1] = cpu_to_be32(0xffffffff);
        cells[cpu * 4 + 2] = cpu_to_be32(intc_phandles[cpu]);
        cells[cpu * 4 + 3] = cpu_to_be32(IRQ_S_EXT);
    }
    nodename = g_strdup_printf("/soc/interrupt-controller@%" HWADDR_PRIx,
                               (hwaddr)mmap[LINKEDSEMI_C_PLIC].base);
    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_cell(fdt, nodename, "#address-cells", 0);
    qemu_fdt_setprop_cell(fdt, nodename, "#interrupt-cells", 2);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "thead,c900-plic");
    qemu_fdt_setprop(fdt, nodename, "interrupt-controller", NULL, 0);
    qemu_fdt_setprop(fdt, nodename, "interrupts-extended", cells,
                        num_harts * sizeof(uint32_t) * 4);
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                            HI_CELL(mmap[LINKEDSEMI_C_PLIC].base),
                            LOW_CELL(mmap[LINKEDSEMI_C_PLIC].base),
                            HI_CELL(mmap[LINKEDSEMI_C_PLIC].size),
                            LOW_CELL(mmap[LINKEDSEMI_C_PLIC].size));
    qemu_fdt_setprop_cell(fdt, nodename, "riscv,max-priority",
                    LINKEDSEMI_C_PLIC_NUM_PRIORITIES);
    qemu_fdt_setprop_cell(fdt, nodename, "riscv,ndev",
                    LINKEDSEMI_C_PLIC_NUM_SOURCES - 1);
    qemu_fdt_setprop_cells(fdt, nodename, "phandle", plic_phandle);
    g_free(nodename);
    g_free(cells);

    return plic_phandle;
}

static void create_fdt_clint(void *fdt, const struct MemMapEntry *mmap,
                             int num_harts, const uint32_t *intc_phandles)
{
    uint32_t *cells = g_new0(uint32_t, num_harts * 4);
    char *nodename;
    int cpu;

    for (cpu = 0; cpu < num_harts; cpu++) {
        cells[cpu * 4 + 0] = cpu_to_be32(intc_phandles[cpu]);
        cells[cpu * 4 + 1] = cpu_to_be32(IRQ_M_SOFT);
        cells[cpu * 4 + 2] = cpu_to_be32(intc_phandles[cpu]);
        cells[cpu * 4 + 3] = cpu_to_be32(IRQ_M_TIMER);
    }
    nodename = g_strdup_printf("/soc/clint@%" HWADDR_PRIx,
                               (hwaddr)mmap[LINKEDSEMI_C_CLINT].base);
    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "thead,c900-clint");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_CLINT].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_CLINT].base),
                           HI_CELL(mmap[LINKEDSEMI_C_CLINT].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_CLINT].size));
    qemu_fdt_setprop(fdt, nodename, "interrupts-extended",
                     cells, num_harts * sizeof(uint32_t) * 4);
    g_free(nodename);
    g_free(cells);
}

static char *create_fdt_uart(void *fdt, const struct MemMapEntry *mmap,
                             uint32_t plic_phandle)
{
    char *nodename = g_strdup_printf("/soc/serial@%lx",
                                     (long)mmap[LINKEDSEMI_C_UART12].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "snps,dw-apb-uart");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_UART12].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_UART12].base),
                           HI_CELL(mmap[LINKEDSEMI_C_UART12].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_UART12].size));
    qemu_fdt_setprop_cells(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_UART12_IRQ, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clock-frequency", 37037000);
    qemu_fdt_setprop_cell(fdt, nodename, "current-speed", 1152000);
    qemu_fdt_setprop_cells(fdt, nodename, "reg-shift", 0x2);
    qemu_fdt_setprop_cells(fdt, nodename, "reg-io-width", 0x4);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");

    return nodename;
}

static void create_fdt_chosen(void *fdt, const char *stdout_path,
                              const char *cmdline)
{
    uint8_t rng_seed[32];

    qemu_fdt_add_subnode(fdt, "/chosen");
    qemu_fdt_setprop_string(fdt, "/chosen", "stdout-path", stdout_path);
    if (cmdline && *cmdline) {
        qemu_fdt_setprop_string(fdt, "/chosen", "bootargs", cmdline);
    }

    qemu_guest_getrandom_nofail(rng_seed, sizeof(rng_seed));
    qemu_fdt_setprop(fdt, "/chosen", "rng-seed", rng_seed, sizeof(rng_seed));
}

/*
 * Fixed clock nodes: the core clock feeds the RGMII0/SGMII0 CSR/PTP
 * clocks, spi_clk feeds the FWSPI controller (50 MHz, as in
 * ls2010-common.dtsi).  They are created before their consumers so the
 * latter can reference their phandles.  Like the board DTS (lsbmc_evk.dts),
 * keep them at the root: a clock has no reg, so placing it under the /soc
 * simple-bus would be invalid.
 */
static uint32_t create_fdt_fixed_clock(void *fdt, const char *nodename,
                                       uint32_t frequency, uint32_t *phandle)
{
    uint32_t clk_phandle = (*phandle)++;

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "fixed-clock");
    qemu_fdt_setprop_cell(fdt, nodename, "#clock-cells", 0);
    qemu_fdt_setprop_cell(fdt, nodename, "clock-frequency", frequency);
    qemu_fdt_setprop_cell(fdt, nodename, "phandle", clk_phandle);

    return clk_phandle;
}

static void create_fdt_gmac(void *fdt, const struct MemMapEntry *mmap,
                            const LinkedsemiCGmac *gmac, DeviceState *dev,
                            uint32_t plic_phandle, uint32_t clk_phandle)
{
    /*
     * The generic stmmac platform driver only matches "snps,dwmac", while
     * stmmac_probe_config_dt() selects DWMAC_CORE_GMAC4 when any of
     * stmmac_gmac4_compats[] (which includes "snps,dwmac-5.20") matches.
     * Both strings are therefore required, in this order, exactly like the
     * board DTS in U-Boot (lsbmc_evk.dts).
     */
    static const char * const gmac_compat[2] = {
        "snps,dwmac", "snps,dwmac-5.20"
    };
    char *nodename = g_strdup_printf("/soc/ethernet@%lx",
                                     (long)mmap[gmac->memmap_idx].base);
    char *fixed_link;

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string_array(fdt, nodename, "compatible",
                                  (char **)&gmac_compat,
                                  ARRAY_SIZE(gmac_compat));
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[gmac->memmap_idx].base),
                           LOW_CELL(mmap[gmac->memmap_idx].base),
                           HI_CELL(mmap[gmac->memmap_idx].size),
                           LOW_CELL(mmap[gmac->memmap_idx].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", gmac->irq, 4);
    qemu_fdt_setprop_string(fdt, nodename, "interrupt-names", "macirq");
    qemu_fdt_setprop_string(fdt, nodename, "phy-mode", gmac->phy_mode);
    qemu_fdt_setprop_cell(fdt, nodename, "rx-fifo-depth", 2048);
    qemu_fdt_setprop_cell(fdt, nodename, "tx-fifo-depth", 2048);
    /*
     * No jumbo frames: the model drops RX frames larger than a VLAN-tagged
     * 1500-byte MTU frame.  Cap the driver's max_mtu at 1500 as well, so
     * userspace cannot select an MTU the device cannot handle.
     */
    qemu_fdt_setprop_cell(fdt, nodename, "max-frame-size", 1500);
    qemu_fdt_setprop_cell(fdt, nodename, "snps,ps-speed", 1000);
    qemu_fdt_setprop_cell(fdt, nodename, "snps,txpbl", 16);
    qemu_fdt_setprop_cell(fdt, nodename, "snps,rxpbl", 16);
    qemu_fdt_setprop_cell(fdt, nodename, "clocks", clk_phandle);
    qemu_fdt_setprop_string(fdt, nodename, "clock-names", "stmmaceth");
    qemu_fdt_setprop(fdt, nodename, "local-mac-address",
                     LINKEDSEMI_DWMAC(dev)->conf.macaddr.a,
                     sizeof(LINKEDSEMI_DWMAC(dev)->conf.macaddr.a));
    qemu_fdt_setprop_string(fdt, "/aliases", gmac->alias, nodename);

    /*
     * Fixed link: the emulated MAC always reports 1 Gbit/s full duplex.
     * This matches the board DTS and avoids an emulated MDIO/PHY, which
     * the stmmac fixed-link path does not probe.
     */
    fixed_link = g_strdup_printf("%s/fixed-link", nodename);
    qemu_fdt_add_subnode(fdt, fixed_link);
    qemu_fdt_setprop_cell(fdt, fixed_link, "speed", 1000);
    qemu_fdt_setprop(fdt, fixed_link, "full-duplex", NULL, 0);
    g_free(fixed_link);
    g_free(nodename);
}

static void create_fdt_spi(void *fdt, const struct MemMapEntry *mmap,
                           const LinkedsemiCSpi *spi, int id,
                           uint32_t plic_phandle, uint32_t clk_phandle)
{
    const struct MemMapEntry *mm = &mmap[spi->memmap_idx];
    g_autofree char *nodename = g_strdup_printf("/soc/spi@%lx", (long)mm->base);
    g_autofree char *alias = g_strdup_printf("spi%d", id);

    qemu_fdt_add_subnode(fdt, nodename);
    /* Without aliases U-Boot numbers the buses in reverse DT order */
    qemu_fdt_setprop_string(fdt, "/aliases", alias, nodename);
    qemu_fdt_setprop_string_array(fdt, nodename, "compatible",
                                  (char **)spi->compatible,
                                  spi->num_compatible);
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mm->base), LOW_CELL(mm->base),
                           HI_CELL(mm->size), LOW_CELL(mm->size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", spi->irq, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "num-cs", spi->num_cs);
    qemu_fdt_setprop_cell(fdt, nodename, "reg-io-width", 4);
    if (spi->max_freq) {
        /* U-Boot's dw_spi reads the bus clock from this node */
        qemu_fdt_setprop_cell(fdt, nodename, "spi-max-frequency",
                              spi->max_freq);
    }
    qemu_fdt_setprop_cell(fdt, nodename, "clocks", clk_phandle);
    qemu_fdt_setprop_cell(fdt, nodename, "#address-cells", 1);
    qemu_fdt_setprop_cell(fdt, nodename, "#size-cells", 0);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
}

/*
 * Board-level SPI devices, from ls2010-common.dtsi and
 * ls2010-flash-layout.dtsi.  They are kept out of the SoC controller
 * description above, just like the board init code that instantiates the
 * devices themselves.
 */
static void create_fdt_fwspi_clients(void *fdt,
                                     const struct MemMapEntry *mmap,
                                     uint32_t ahb_dma_phandle)
{
    g_autofree char *nodename = g_strdup_printf("/soc/spi@%lx",
                                     (long)mmap[LINKEDSEMI_C_FWSPI].base);
    g_autofree char *flash = g_strdup_printf("%s/flash@0", nodename);

    /*
     * RX DMA on handshake interface 1, TX DMA on interface 0 (matches the
     * dma_handshake_connect() wiring in the machine init).
     */
    qemu_fdt_setprop_cells(fdt, nodename, "dmas",
                           ahb_dma_phandle, 1, 0, 0,
                           ahb_dma_phandle, 0, 0, 0);
    qemu_fdt_setprop(fdt, nodename, "dma-names", "rx\0tx",
                     sizeof("rx\0tx"));

    qemu_fdt_add_subnode(fdt, flash);
    qemu_fdt_setprop_string(fdt, flash, "compatible", "jedec,spi-nor");
    qemu_fdt_setprop_cell(fdt, flash, "reg", 0);
    qemu_fdt_setprop_cell(fdt, flash, "spi-max-frequency", 50000000);
    qemu_fdt_setprop_cell(fdt, flash, "spi-tx-bus-width", 1);
    qemu_fdt_setprop_cell(fdt, flash, "spi-rx-bus-width", 1);
}

static void create_fdt_spi_spidev(void *fdt,
                                  const struct MemMapEntry *mmap,
                                  int memmap_idx)
{
    g_autofree char *nodename = g_strdup_printf("/soc/spi@%lx",
                                     (long)mmap[memmap_idx].base);
    g_autofree char *spidev = g_strdup_printf("%s/spidev@0", nodename);

    qemu_fdt_add_subnode(fdt, spidev);
    qemu_fdt_setprop_string(fdt, spidev, "compatible", "rohm,dh2228fv");
    qemu_fdt_setprop_cell(fdt, spidev, "reg", 0);
    qemu_fdt_setprop_cell(fdt, spidev, "spi-max-frequency", 50000000);
}

static void create_fdt_spi_board_clients(void *fdt,
                                         const struct MemMapEntry *mmap,
                                         uint32_t ahb_dma_phandle)
{
    create_fdt_fwspi_clients(fdt, mmap, ahb_dma_phandle);
    create_fdt_spi_spidev(fdt, mmap, LINKEDSEMI_C_SPI0);
    create_fdt_spi_spidev(fdt, mmap, LINKEDSEMI_C_SPI1);
    create_fdt_spi_spidev(fdt, mmap, LINKEDSEMI_C_SPI2);
}

static void create_fdt_i2c(void *fdt, const struct MemMapEntry *mmap,
                           int memmap_idx, int irq, int id,
                           uint32_t plic_phandle)
{
    g_autofree char *nodename = g_strdup_printf("/soc/i2c@%lx",
                                                (long)mmap[memmap_idx].base);
    g_autofree char *alias = g_strdup_printf("i2c%d", id);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "linkedsemi,ls-i2c");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[memmap_idx].base),
                           LOW_CELL(mmap[memmap_idx].base),
                           HI_CELL(mmap[memmap_idx].size),
                           LOW_CELL(mmap[memmap_idx].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clock-frequency", 16000000);
    qemu_fdt_setprop_cell(fdt, nodename, "#address-cells", 1);
    qemu_fdt_setprop_cell(fdt, nodename, "#size-cells", 0);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    qemu_fdt_setprop_string(fdt, "/aliases", alias, nodename);
}


static void create_fdt_i3c(void *fdt, const struct MemMapEntry *mmap,
                           int memmap_idx, int irq, int id,
                           uint32_t plic_phandle)
{
    g_autofree char *nodename = g_strdup_printf("/soc/i3c@%lx",
                                                (long)mmap[memmap_idx].base);
    g_autofree char *alias = g_strdup_printf("i3c%d", id);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "linkedsemi,i3c");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[memmap_idx].base),
                           LOW_CELL(mmap[memmap_idx].base),
                           HI_CELL(mmap[memmap_idx].size),
                           LOW_CELL(mmap[memmap_idx].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 0x4);
    /*
     * Timing values are software-visible estimates only; this model does not
     * simulate wire timing.  The clock is the SoC PCLK used by the driver's
     * SCL divider calculation.
     */
    qemu_fdt_setprop_cell(fdt, nodename, "clock-frequency", 50000000);
    qemu_fdt_setprop_cell(fdt, nodename, "i3c-scl-hz", 1000000);
    qemu_fdt_setprop_cell(fdt, nodename, "i2c-scl-hz", 400000);
    qemu_fdt_setprop_cell(fdt, nodename, "#address-cells", 3);
    qemu_fdt_setprop_cell(fdt, nodename, "#size-cells", 0);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    qemu_fdt_setprop_string(fdt, "/aliases", alias, nodename);
}


static void create_fdt_gpio(void *fdt, const struct MemMapEntry *mmap,
                            uint32_t plic_phandle)
{
    const char *intr_names[] = { "intr0", "intr1" };
    char *nodename = g_strdup_printf("/soc/gpio@%lx",
                                     (long)mmap[LINKEDSEMI_C_GPIO0].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "linkedsemi,ls2010-gpio");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_GPIO0].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_GPIO0].base),
                           HI_CELL(mmap[LINKEDSEMI_C_GPIO0].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_GPIO0].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_GPIO0_EXT0_IRQ, 4,
                           LINKEDSEMI_C_GPIO0_EXT1_IRQ, 4);
    qemu_fdt_setprop_string_array(fdt, nodename, "interrupt-names",
                                  (char **)intr_names, ARRAY_SIZE(intr_names));
    qemu_fdt_setprop(fdt, nodename, "interrupt-controller", NULL, 0);
    qemu_fdt_setprop_cell(fdt, nodename, "#interrupt-cells", 2);
    qemu_fdt_setprop(fdt, nodename, "gpio-controller", NULL, 0);
    qemu_fdt_setprop_cell(fdt, nodename, "#gpio-cells", 2);
    qemu_fdt_setprop_cell(fdt, nodename, "ngpios", LS_GPIO_NUM_PADS);
    g_free(nodename);
}

static void create_fdt_adc(void *fdt, const struct MemMapEntry *mmap,
                           int memmap_idx, int irq, uint32_t plic_phandle)
{
    char *nodename = g_strdup_printf("/soc/adc@%lx",
                                     (long)mmap[memmap_idx].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "linkedsemi,ls2010-adc12b");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[memmap_idx].base),
                           LOW_CELL(mmap[memmap_idx].base),
                           HI_CELL(mmap[memmap_idx].size),
                           LOW_CELL(mmap[memmap_idx].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    /* thead,c900-plic: #interrupt-cells = 2 (<source flags>), level-high */
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "#io-channel-cells", 1);
    qemu_fdt_setprop_cell(fdt, nodename, "linkedsemi,vref-mv", 2500);
    qemu_fdt_setprop_cell(fdt, nodename, "linkedsemi,adc-clk-div", 36);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}

static void create_fdt_jtagm(void *fdt, const struct MemMapEntry *mmap,
                             int memmap_idx, int irq,
                             uint32_t plic_phandle, uint32_t clk_phandle)
{
    /* Linux and Zephyr drivers match on the first and second entry. */
    static const char * const jtagm_compat[] = {
        "linkedsemi,ls-jtag-master",
        "linkedsemi,ls-jtag",
    };
    const struct MemMapEntry *mm = &mmap[memmap_idx];
    g_autofree char *nodename =
        g_strdup_printf("/soc/jtagm@%lx", (long)mm->base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string_array(fdt, nodename, "compatible",
                                  (char **)jtagm_compat,
                                  ARRAY_SIZE(jtagm_compat));
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mm->base), LOW_CELL(mm->base),
                           HI_CELL(mm->size), LOW_CELL(mm->size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clocks", clk_phandle);
    qemu_fdt_setprop_string(fdt, nodename, "clock-names",
                            "jtag-master-clk");
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
}

static void create_fdt_rtc(void *fdt, const struct MemMapEntry *mmap,
                           uint32_t plic_phandle)
{
    char *nodename = g_strdup_printf("/soc/rtc@%lx",
                                     (long)mmap[LINKEDSEMI_C_RTC].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "linkedsemi,ls-rtc");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_RTC].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_RTC].base),
                           HI_CELL(mmap[LINKEDSEMI_C_RTC].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_RTC].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_RTC_IRQ, 4);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}


static void create_fdt_pwm(void *fdt, const struct MemMapEntry *mmap,
                           uint32_t plic_phandle)
{
    char *nodename = g_strdup_printf("/soc/pwm@%lx",
                                     (long)mmap[LINKEDSEMI_C_PWM].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "linkedsemi,ls-pwm");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_PWM].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_PWM].base),
                           HI_CELL(mmap[LINKEDSEMI_C_PWM].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_PWM].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_PWM_IRQ, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clock-frequency",
                          LINKEDSEMI_PWM_CLK_HZ);
    qemu_fdt_setprop_cell(fdt, nodename, "prescaler", 0);
    qemu_fdt_setprop_cell(fdt, nodename, "linkedsemi,num-channels", 8);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}


/*
 * FAN_TACH (UM 3.33), bound by the vendor "linkedsemi-cap" driver.
 *
 * The block is called "cap" everywhere in the manual and in the driver, so the
 * node is cap@42121000 and the compatible is linkedsemi,ls-cap.
 *
 * The driver has two register layouts and selects the 16 channel one (the only
 * one the manual documents) with the boolean "linkedsemi,cap-v2" property.
 * "channels" is not a count: it is one tachN_ctrl value per channel, so 16
 * cells of 1 enable all 16 channels in mode 0.  prescaler is written straight
 * to pre_div and has to be large enough to keep a whole half pulse inside the
 * 16 bit capture counter: with no division a pulse wider than 1.77 ms
 * overflows, which is below 8500 rpm with 2 pulses per revolution.  36 (37
 * APB clocks per tick, ~1.001 MHz) covers everything from ~229 rpm up.
 */
static void create_fdt_cap(void *fdt, const struct MemMapEntry *mmap,
                           uint32_t plic_phandle)
{
    char *nodename = g_strdup_printf("/soc/cap@%lx",
                                     (long)mmap[LINKEDSEMI_C_CAP].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "linkedsemi,ls-cap");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_CAP].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_CAP].base),
                           HI_CELL(mmap[LINKEDSEMI_C_CAP].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_CAP].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_CAP_IRQ, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clock-frequency",
                          LINKEDSEMI_TACH_CLK_HZ);
    qemu_fdt_setprop_cell(fdt, nodename, "prescaler", 36);
    qemu_fdt_setprop(fdt, nodename, "linkedsemi,cap-v2", NULL, 0);
    qemu_fdt_setprop_cells(fdt, nodename, "channels",
                           1, 1, 1, 1, 1, 1, 1, 1,
                           1, 1, 1, 1, 1, 1, 1, 1);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}


static void create_fdt_wdt(void *fdt, const struct MemMapEntry *mmap,
                           int idx, int irq, uint32_t plic_phandle)
{
    char *nodename = g_strdup_printf("/soc/watchdog@%lx",
                                     (long)mmap[idx].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "linkedsemi,ls-wdt");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[idx].base),
                           LOW_CELL(mmap[idx].base),
                           HI_CELL(mmap[idx].size),
                           LOW_CELL(mmap[idx].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 4);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}


static void create_fdt_usb(void *fdt, const struct MemMapEntry *mmap,
                           int idx, int irq, uint32_t plic_phandle)
{
    /*
     * The vendor kernel binds these controllers through xhci-plat and its
     * board DTS only ever uses the "generic-xhci" compatible (CONFIG_USB_DWC3
     * is disabled in the shipped kernel), so keep that string; there is no
     * DWC3 glue node above the controller.
     */
    char *nodename = g_strdup_printf("/soc/usb@%lx", (long)mmap[idx].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "generic-xhci");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[idx].base),
                           LOW_CELL(mmap[idx].base),
                           HI_CELL(LINKEDSEMI_C_USB_REG_SIZE),
                           LOW_CELL(LINKEDSEMI_C_USB_REG_SIZE));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 4);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}


static void create_fdt_emmc(void *fdt, const struct MemMapEntry *mmap,
                             uint32_t plic_phandle, uint32_t clk_phandle)
{
    /*
     * The generic Synopsys binding is what Linux's sdhci-of-dwcmshc
     * expects for a DWC_mshc with a plain SDHCI register interface, so
     * keep it first.  U-Boot's DWC_mshc driver (MMC_SDHCI_SNPS) only
     * matches the TH1520 compatible, so advertise that as a fallback.
     */
    static const char * const sdhci_compat[2] = {
        "snps,dwcmshc-sdhci", "thead,th1520-dwcmshc"
    };
    char *nodename = g_strdup_printf("/soc/mmc@%lx",
                                     (long)mmap[LINKEDSEMI_C_EMMC].base);

    /* Synopsys DWC_mshc, driven by sdhci-of-dwcmshc (snps,dwcmshc-sdhci) */
    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string_array(fdt, nodename, "compatible",
                                  (char **)&sdhci_compat,
                                  ARRAY_SIZE(sdhci_compat));
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_EMMC].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_EMMC].base),
                           HI_CELL(mmap[LINKEDSEMI_C_EMMC].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_EMMC].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_EMMC_IRQ, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clocks", clk_phandle);
    qemu_fdt_setprop_string(fdt, nodename, "clock-names", "core");
    /* eMMC on the board: 8-bit data lines, soldered (non-removable) */
    qemu_fdt_setprop_cell(fdt, nodename, "bus-width", 8);
    qemu_fdt_setprop(fdt, nodename, "non-removable", NULL, 0);
    qemu_fdt_setprop(fdt, nodename, "no-sd", NULL, 0);
    qemu_fdt_setprop(fdt, nodename, "no-sdio", NULL, 0);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}

static void create_fdt_sgpio(void *fdt, const struct MemMapEntry *mmap,
                             int memmap_idx, int irq, int id,
                             uint32_t plic_phandle, uint32_t clk_phandle)
{
    const struct MemMapEntry *mm = &mmap[memmap_idx];
    g_autofree char *nodename = g_strdup_printf("/soc/sgpio@%lx",
                                                (long)mm->base);
    g_autofree char *alias = g_strdup_printf("sgpio%d", id);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "linkedsemi,sgpiom");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mm->base), LOW_CELL(mm->base),
                           HI_CELL(mm->size), LOW_CELL(mm->size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clocks", clk_phandle);
    /* 8 groups x 32 lanes; the driver multiplies this by two for in + out */
    qemu_fdt_setprop_cell(fdt, nodename, "ngpios", 256);
    /* SGPIO frame clock, low enough for a long 74LV165/74LV595 chain */
    qemu_fdt_setprop_cell(fdt, nodename, "bus-frequency", 1000000);
    qemu_fdt_setprop_string(fdt, "/aliases", alias, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
}

/*
 * The monitor is a passive snooper, so its node carries no bus properties:
 * just the register window, the interrupt and the sampling clock.
 */
static void create_fdt_sgpio_mon(void *fdt, const struct MemMapEntry *mmap,
                                 int memmap_idx, int irq, int id,
                                 uint32_t plic_phandle, uint32_t clk_phandle)
{
    const struct MemMapEntry *mm = &mmap[memmap_idx];
    g_autofree char *nodename = g_strdup_printf("/soc/sgpio-mon@%lx",
                                                (long)mm->base);
    g_autofree char *alias = g_strdup_printf("sgpio-mon%d", id);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "linkedsemi,sgpio-mon");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mm->base), LOW_CELL(mm->base),
                           HI_CELL(mm->size), LOW_CELL(mm->size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts", irq, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clocks", clk_phandle);
    qemu_fdt_setprop_string(fdt, "/aliases", alias, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
}

static void create_fdt_trng(void *fdt, const struct MemMapEntry *mmap,
                            uint32_t plic_phandle)
{
    const struct MemMapEntry *mm = &mmap[LINKEDSEMI_C_TRNG];
    g_autofree char *nodename = g_strdup_printf("/soc/trng@%lx",
                                                (long)mm->base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "linkedsemi,ls-dwtrng");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mm->base), LOW_CELL(mm->base),
                           HI_CELL(mm->size), LOW_CELL(mm->size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_TRNG_IRQ, 4);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
}

static void create_fdt_otbn(void *fdt, const struct MemMapEntry *mmap,
                            uint32_t plic_phandle)
{
    const struct MemMapEntry *mm = &mmap[LINKEDSEMI_C_OTBN];
    g_autofree char *nodename = g_strdup_printf("/soc/crypto@%lx",
                                                (long)mm->base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "linkedsemi,otbn");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mm->base), LOW_CELL(mm->base),
                           HI_CELL(mm->size), LOW_CELL(mm->size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_OTBN_IRQ, 4);
    qemu_fdt_setprop_string(fdt, nodename, "interrupt-names", "otbn");
    /* cpu0_sys_cfg: the driver ioremaps it for the clock gates and EDN/OTP */
    qemu_fdt_setprop_cell(fdt, nodename, "linkedsemi,sysc-base",
                          (uint32_t)mmap[LINKEDSEMI_C_CPU0_SYSCON].base);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
}

static void create_fdt_sd0(void *fdt, const struct MemMapEntry *mmap,
                           uint32_t plic_phandle, uint32_t clk_phandle)
{
    static const char * const sdhci_compat[2] = {
        "snps,dwcmshc-sdhci", "thead,th1520-dwcmshc"
    };
    char *nodename = g_strdup_printf("/soc/sd0@%lx",
                                     (long)mmap[LINKEDSEMI_C_SD0].base);
    char *emmc_node = g_strdup_printf("/soc/mmc@%lx",
                                      (long)mmap[LINKEDSEMI_C_EMMC].base);

    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string_array(fdt, nodename, "compatible",
                                  (char **)&sdhci_compat,
                                  ARRAY_SIZE(sdhci_compat));
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_SD0].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_SD0].base),
                           HI_CELL(mmap[LINKEDSEMI_C_SD0].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_SD0].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_SD0_IRQ, 4);
    qemu_fdt_setprop_cell(fdt, nodename, "clocks", clk_phandle);
    qemu_fdt_setprop_string(fdt, nodename, "clock-names", "core");
    /* removable 4-bit SD slot, card detect not routed to a GPIO */
    qemu_fdt_setprop_cell(fdt, nodename, "bus-width", 4);
    qemu_fdt_setprop(fdt, nodename, "broken-cd", NULL, 0);
    qemu_fdt_setprop(fdt, nodename, "disable-wp", NULL, 0);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");

    /*
     * Both controllers are DWC_mshc, so give them deterministic host numbers:
     * the soldered eMMC becomes mmc0 (/dev/mmcblk0) and the slot mmc1
     * (/dev/mmcblk1), independent of probe order.
     */
    qemu_fdt_setprop_string(fdt, "/aliases", "mmc0", emmc_node);
    qemu_fdt_setprop_string(fdt, "/aliases", "mmc1", nodename);

    g_free(emmc_node);
    g_free(nodename);
}


static uint32_t create_fdt_ahb_dma(void *fdt, const struct MemMapEntry *mmap,
                                   uint32_t plic_phandle, uint32_t *phandle)
{
    char *nodename = g_strdup_printf("/soc/dma-controller@%lx",
                                     (long)mmap[LINKEDSEMI_C_AHB_DMA].base);
    uint32_t dma_phandle = ++(*phandle);

    /* AHB DMA: Synopsys DW_ahb_dmac (dw_dmac driver, snps,dma-spear1340) */
    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "snps,dma-spear1340");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_AHB_DMA].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_AHB_DMA].base),
                           HI_CELL(mmap[LINKEDSEMI_C_AHB_DMA].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_AHB_DMA].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    /* thead,c900-plic: #interrupt-cells = 2 (<source flags>), level-high */
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_AHB_DMA_IRQ, 0x4);
    qemu_fdt_setprop_cell(fdt, nodename, "#dma-cells", 3);
    qemu_fdt_setprop_cell(fdt, nodename, "dma-masters", 1);
    qemu_fdt_setprop_cell(fdt, nodename, "dma-channels", 8);
    qemu_fdt_setprop_cell(fdt, nodename, "chan_allocation_order", 0);
    qemu_fdt_setprop_cell(fdt, nodename, "chan_priority", 0);
    qemu_fdt_setprop_cell(fdt, nodename, "block_size", 0x7ff);
    qemu_fdt_setprop_cell(fdt, nodename, "data-width", 4);
    qemu_fdt_setprop_cells(fdt, nodename, "multi-block",
                           1, 1, 1, 1, 1, 1, 1, 1);
    qemu_fdt_setprop_cells(fdt, nodename, "snps,max-burst-len",
                           8, 8, 8, 8, 8, 8, 8, 8);
    qemu_fdt_setprop_cell(fdt, nodename, "phandle", dma_phandle);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);

    return dma_phandle;
}

static void create_fdt_axi_dma(void *fdt, const struct MemMapEntry *mmap,
                               uint32_t plic_phandle, uint32_t clk_phandle)
{
    char *nodename = g_strdup_printf("/soc/dma-controller@%lx",
                                     (long)mmap[LINKEDSEMI_C_AXI_DMA].base);

    /* AXI DMA: Synopsys DW_axi_dmac (dw-axi-dmac driver, snps,axi-dma-1.01a) */
    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible",
                            "snps,axi-dma-1.01a");
    qemu_fdt_setprop_cells(fdt, nodename, "reg",
                           HI_CELL(mmap[LINKEDSEMI_C_AXI_DMA].base),
                           LOW_CELL(mmap[LINKEDSEMI_C_AXI_DMA].base),
                           HI_CELL(mmap[LINKEDSEMI_C_AXI_DMA].size),
                           LOW_CELL(mmap[LINKEDSEMI_C_AXI_DMA].size));
    qemu_fdt_setprop_cell(fdt, nodename, "interrupt-parent", plic_phandle);
    /* thead,c900-plic: #interrupt-cells = 2 (<source flags>), level-high */
    qemu_fdt_setprop_cells(fdt, nodename, "interrupts",
                           LINKEDSEMI_C_AXI_DMA_IRQ, 0x4);
    qemu_fdt_setprop_cells(fdt, nodename, "clocks",
                           clk_phandle, clk_phandle);
    qemu_fdt_setprop(fdt, nodename, "clock-names", "core-clk\0cfgr-clk",
                     sizeof("core-clk\0cfgr-clk"));
    qemu_fdt_setprop_cell(fdt, nodename, "#dma-cells", 1);
    qemu_fdt_setprop_cell(fdt, nodename, "dma-channels", 8);
    qemu_fdt_setprop_cells(fdt, nodename, "snps,block-size",
                           2048, 2048, 2048, 2048, 2048, 2048, 2048, 2048);
    qemu_fdt_setprop_cells(fdt, nodename, "snps,priority",
                           0, 1, 2, 3, 4, 5, 6, 7);
    qemu_fdt_setprop_cell(fdt, nodename, "snps,dma-masters", 1);
    qemu_fdt_setprop_cell(fdt, nodename, "snps,data-width", 3);
    qemu_fdt_setprop_cell(fdt, nodename, "snps,axi-max-burst-len", 4);
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    g_free(nodename);
}

static void *create_fdt(RISCVLinkedsemiCState *s,
                        const struct MemMapEntry *mmap,
                        uint64_t mem_size, const char *cmdline)
{
    MachineState *mc = MACHINE(s);
    uint32_t phandle = 1;
    uint32_t plic_phandle, core_clk_phandle, spi_clk_phandle;
    uint32_t sgpio_clk_phandle;
    uint32_t jtagm_clk_phandle;
    uint32_t ahb_dma_phandle;
    uint32_t *intc_phandles;
    g_autofree char *stdout_path = NULL;
    void *fdt;
    int i;

    fdt = mc->fdt = create_device_tree(&s->fdt_size);
    if (!fdt) {
        error_report("create_device_tree() failed");
        exit(1);
    }

    create_fdt_root(fdt);
    create_fdt_memory(fdt, mmap, mem_size);

    intc_phandles = g_new0(uint32_t, s->soc.num_harts);
    create_fdt_cpus(fdt, s, intc_phandles, &phandle);
    plic_phandle = create_fdt_plic(fdt, mmap, s->soc.num_harts,
                                   intc_phandles, &phandle);
    create_fdt_clint(fdt, mmap, s->soc.num_harts, intc_phandles);
    stdout_path = create_fdt_uart(fdt, mmap, plic_phandle);
    create_fdt_chosen(fdt, stdout_path, cmdline);

    core_clk_phandle = create_fdt_fixed_clock(fdt, "/fixed-clock-core",
                                              4000000, &phandle);
    /* spi_clk is 50 MHz in ls2010-common.dtsi */
    spi_clk_phandle = create_fdt_fixed_clock(fdt, "/fixed-clock-spi",
                                             50000000, &phandle);
  
    sgpio_clk_phandle = create_fdt_fixed_clock(fdt, "/fixed-clock-sgpio",
                                               37037000, &phandle);
    jtagm_clk_phandle = create_fdt_fixed_clock(fdt, "/fixed-clock-jtagm",
                                               37037000, &phandle);
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_gmacs); i++) {
        create_fdt_gmac(fdt, mmap, &linkedsemi_c_gmacs[i], s->gmacs[i],
                        plic_phandle, core_clk_phandle);
    }
    ahb_dma_phandle = create_fdt_ahb_dma(fdt, mmap, plic_phandle, &phandle);
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_spis); i++) {
        create_fdt_spi(fdt, mmap, &linkedsemi_c_spis[i], i, plic_phandle,
                       spi_clk_phandle);
    }
    create_fdt_spi_board_clients(fdt, mmap, ahb_dma_phandle);
    create_fdt_axi_dma(fdt, mmap, plic_phandle, core_clk_phandle);
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_i2cs); i++) {
        create_fdt_i2c(fdt, mmap, linkedsemi_c_i2cs[i].memmap_idx,
                       linkedsemi_c_i2cs[i].irq, i, plic_phandle);
    }
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_i3cs); i++) {
        create_fdt_i3c(fdt, mmap, linkedsemi_c_i3cs[i].memmap_idx,
                       linkedsemi_c_i3cs[i].irq, i, plic_phandle);
    }
    create_fdt_gpio(fdt, mmap, plic_phandle);
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_adcs); i++) {
        create_fdt_adc(fdt, mmap, linkedsemi_c_adcs[i].memmap_idx,
                       linkedsemi_c_adcs[i].irq, plic_phandle);
    }
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_jtagms); i++) {
        create_fdt_jtagm(fdt, mmap, linkedsemi_c_jtagms[i].memmap_idx,
                         linkedsemi_c_jtagms[i].irq, plic_phandle,
                         jtagm_clk_phandle);
    }
    create_fdt_rtc(fdt, mmap, plic_phandle);
    create_fdt_pwm(fdt, mmap, plic_phandle);
    create_fdt_cap(fdt, mmap, plic_phandle);
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_wdts); i++) {
        create_fdt_wdt(fdt, mmap, linkedsemi_c_wdts[i].memmap_idx,
                       linkedsemi_c_wdts[i].irq, plic_phandle);
    }
    create_fdt_emmc(fdt, mmap, plic_phandle, core_clk_phandle);
    create_fdt_sd0(fdt, mmap, plic_phandle, core_clk_phandle);
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_sgpios); i++) {
        create_fdt_sgpio(fdt, mmap, linkedsemi_c_sgpios[i].memmap_idx,
                         linkedsemi_c_sgpios[i].irq, i, plic_phandle,
                         sgpio_clk_phandle);
        create_fdt_sgpio_mon(fdt, mmap,
                             linkedsemi_c_sgpios[i].mon_memmap_idx,
                             linkedsemi_c_sgpios[i].mon_irq, i, plic_phandle,
                             sgpio_clk_phandle);
    }
    create_fdt_trng(fdt, mmap, plic_phandle);
    create_fdt_otbn(fdt, mmap, plic_phandle);
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_usbs); i++) {
        create_fdt_usb(fdt, mmap, linkedsemi_c_usbs[i].memmap_idx,
                       linkedsemi_c_usbs[i].irq, plic_phandle);
    }

    g_free(intc_phandles);
    return fdt;
}

/*
 * Create one USB host controller.
 *
 * All four cores are DWC_usb3 instances driven through QEMU's generic xHCI
 * model; u2_ports/u3_ports select how many USB 2.0 and SuperSpeed root ports
 * the core exposes.
 */
static void linkedsemi_c_usb_create(hwaddr base, hwaddr size, qemu_irq irq,
                                    int u2_ports, int u3_ports)
{
    DeviceState *usb = qdev_new(TYPE_XHCI_SYSBUS);
    g_autofree char *fence_name =
        g_strdup_printf("linkedsemi_c.usb@%" HWADDR_PRIx "-tail", base);

    /*
     * UM 3.34 / 3.35 report 64 device slots and one interrupter, but two
     * properties need care:
     *
     *  - 'slots' has to be set explicitly.  xhci-sysbus declares it with
     *    a default, yet instance_init re-initialises the embedded
     *    XHCIState afterwards, leaving numslots at 0, which
     *    usb_xhci_init() then clamps to 1: a controller that can host
     *    exactly one USB device.
     *  - the port counts exceed the datasheet's.  QEMU inserts a USB 1.1
     *    hub whenever a device claims the last free port of a bus
     *    (hw/usb/bus.c:413), so a single-port controller would run every
     *    device at 12 Mb/s behind that hub; and a SuperSpeed port only
     *    accepts SuperSpeed devices (usb_check_attach() rejects slower
     *    ones), so the USB 3.0 cores keep a spare U2 port for high-speed
     *    devices next to the SS port.
     */
    qdev_prop_set_uint32(usb, "p2", u2_ports);
    qdev_prop_set_uint32(usb, "p3", u3_ports);
    qdev_prop_set_uint32(usb, "slots", 64);
    qdev_prop_set_uint32(usb, "intrs", 1);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(usb), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(usb), 0, base);
    sysbus_connect_irq(SYS_BUS_DEVICE(usb), 0, irq);

    /*
     * QEMU's xHCI model only decodes the low 16 KiB of the register file,
     * so fence the rest of the AXI window (512 KiB for the USB 2.0 cores,
     * 1 MiB for the USB 3.0 ones): unknown accesses then read as zero
     * instead of hitting unassigned memory.
     */
    create_unimplemented_device(fence_name, base + XHCI_LEN_REGS,
                                size - XHCI_LEN_REGS);
}

/*
 * Create the SD slot controller.
 *
 * Same DWC_mshc IP as the soldered eMMC, so it is the same QEMU model with a
 * different capability word: a removable 4-bit slot instead of an embedded
 * 8-bit device.  Only the standard SDHCI register window (0x100 bytes) is
 * modelled; the rest of the 16 KiB aperture - the Command Queue block at
 * 0x180, the DWC vendor registers at 0x508 and the shared bus control at 0xF6C
 * - is mapped as "unimplemented" so the guest reads zero instead of faulting
 * and therefore never enables features the model lacks.
 *
 * The card comes from the second '-drive if=sd' (index 1); the eMMC instance
 * owns index 0.
 */
static void linkedsemi_c_sd_create(hwaddr base, hwaddr size, qemu_irq irq)
{
    DeviceState *sdhci = qdev_new(TYPE_SYSBUS_SDHCI);
    DriveInfo *sd_dinfo;

    /*
     * QEMU's sdhci only accepts spec v2/v3 (sdhci_init_readonly_registers()
     * rejects 4), so HOST_CNTRL_VERS reads 0x2402: vendor byte 0x24 is QEMU's
     * own id (SDHC_HCVER_VENDOR; the manual has 0x0 there and the model cannot
     * override it) and the low byte is spec v3.00.  The manual reports 0x0005
     * (SD Host v4.20).  Nothing the model implements differs.
     */
    qdev_prop_set_uint8(sdhci, "sd-spec-version", 3);
    qdev_prop_set_uint64(sdhci, "capareg", LINKEDSEMI_C_SD0_CAPAB);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(sdhci), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(sdhci), 0, base);
    sysbus_connect_irq(SYS_BUS_DEVICE(sdhci), 0, irq);

    create_unimplemented_device("linkedsemi_c.sd0-vendor", base + 0x100,
                                size - 0x100);

    sd_dinfo = drive_get(IF_SD, 0, 1);
    if (!sd_dinfo) {
        return;
    }

    DeviceState *card = qdev_new(TYPE_SD_CARD);

    qdev_prop_set_drive_err(card, "drive", blk_by_legacy_dinfo(sd_dinfo),
                            &error_fatal);
    qdev_realize_and_unref(card, qdev_get_child_bus(sdhci, "sd-bus"),
                           &error_fatal);
}

/*
 * Create one JTAG master controller and its private TAP target peer.  The
 * peer is parented to the machine and kept alive by the master's strong
 * "target" link property.
 */
static void linkedsemi_c_jtagm_create(MachineState *machine, hwaddr base,
                                      qemu_irq irq)
{
    DeviceState *tap = qdev_new(TYPE_JTAG_TAP);
    g_autofree char *tap_name =
        g_strdup_printf("jtagm-tap@%" HWADDR_PRIx, base);

    object_property_add_child(OBJECT(machine), tap_name, OBJECT(tap));
    qdev_realize(tap, NULL, &error_fatal);
    linkedsemi_jtagm_create(base, irq, OBJECT(tap));
    object_unref(OBJECT(tap));
}

/*
 * Create the Synopsys DWC_mshc SDHCI controller and attach the board's
 * soldered eMMC to its SD bus.
 *
 * Only the standard SDHCI register window (0x100 bytes) is modelled.  Map
 * the rest of the DWC_mshc register space (PHY at 0x300, vendor registers at
 * 0x500) as an unimplemented device so drivers that program the PHY get
 * read-as-zero/write-ignored accesses instead of an unmapped access fault.
 *
 * The card is backed by '-drive if=sd,file=...' when a raw image is provided.
 * When boot_partition_size is non-zero, the image holds two boot partitions
 * followed by the user area: [boot0][boot1][user].  Each boot partition is
 * boot_partition_size bytes; the card reports the remaining user area as its
 * capacity.
 */
static void linkedsemi_c_emmc_create(hwaddr base, hwaddr size, qemu_irq irq,
                                     uint64_t boot_partition_size)
{
    DeviceState *sdhci = qdev_new(TYPE_SYSBUS_SDHCI);
    DriveInfo *sd_dinfo;

    qdev_prop_set_uint8(sdhci, "sd-spec-version", 3);
    qdev_prop_set_uint64(sdhci, "capareg", LINKEDSEMI_C_EMMC_CAPAB);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(sdhci), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(sdhci), 0, base);
    sysbus_connect_irq(SYS_BUS_DEVICE(sdhci), 0, irq);

    create_unimplemented_device("linkedsemi_c.sdhci-vendor", base + 0x100,
                                size - 0x100);

    sd_dinfo = drive_get(IF_SD, 0, 0);
    if (!sd_dinfo) {
        return;
    }

    BlockBackend *blk = blk_by_legacy_dinfo(sd_dinfo);
    DeviceState *card = qdev_new(TYPE_EMMC);

    if (boot_partition_size) {
        int64_t image_size = blk_getlength(blk);

        /* EXT_CSD_BOOT_MULT counts 128 KiB units in a single byte */
        if (boot_partition_size % (128 * KiB) ||
            boot_partition_size > 255 * 128 * KiB) {
            error_report("emmc-boot-partition-size must be a multiple of "
                         "128 KiB and at most 255 * 128 KiB");
            exit(1);
        }
        if (image_size <= 0 ||
            (uint64_t)image_size <= 2 * boot_partition_size) {
            error_report("eMMC image must be larger than the two "
                         "emmc-boot-partition-size areas");
            exit(1);
        }
        qdev_prop_set_uint64(card, "boot-partition-size",
                             boot_partition_size);
    }

    qdev_prop_set_drive_err(card, "drive", blk, &error_fatal);
    qdev_realize_and_unref(card, qdev_get_child_bus(sdhci, "sd-bus"),
                           &error_fatal);
}

static void linkedsemi_c_init(MachineState *machine)
{
    qemu_irq irqs[LINKEDSEMI_C_PLIC_NUM_SOURCES];
    RISCVLinkedsemiCState *s = RISCV_LINKEDSEMI_C_MACHINE(machine);
    MemoryRegion *system_memory = get_system_memory();
    MemoryRegion *sram = g_new(MemoryRegion, 1);
    char *plic_hart_config;
    int i;
    unsigned int smp_cpus = machine->smp.cpus;

    uint64_t kernel_entry = 0;

    /* Initialize SOC */
    object_initialize_child(OBJECT(machine), "soc", &s->soc,
                            TYPE_RISCV_HART_ARRAY);
    object_property_set_str(OBJECT(&s->soc), "cpu-type", machine->cpu_type,
                            &error_abort);
    object_property_set_int(OBJECT(&s->soc),  "num-harts", smp_cpus,
                            &error_abort);

    object_property_set_uint(OBJECT(&s->soc), "resetvec",
                                 linkedsemi_c_memmap[LINKEDSEMI_C_SRAM0].base,
                                 &error_abort);
    sysbus_realize(SYS_BUS_DEVICE(&s->soc), &error_abort);
    s->soc.harts[0].env.elf_start = kernel_entry;

    /* Register SRAM0 */
    memory_region_init_ram(sram, NULL, "linkedsemi_c.sram0",
                           linkedsemi_c_memmap[LINKEDSEMI_C_SRAM0].size,
                           &error_fatal);
    memory_region_add_subregion(system_memory,
                                linkedsemi_c_memmap[LINKEDSEMI_C_SRAM0].base,
                                sram);

    /* Register boot ROM */
    MemoryRegion *rom = g_new(MemoryRegion, 1);
    memory_region_init_ram(rom, NULL, "linkedsemi_c.rom",
                           linkedsemi_c_memmap[LINKEDSEMI_C_ROM].size,
                           &error_fatal);
    memory_region_add_subregion(system_memory,
                                linkedsemi_c_memmap[LINKEDSEMI_C_ROM].base,
                                rom);

    /* Register SRAM2 */
    MemoryRegion *sram2 = g_new(MemoryRegion, 1);
    memory_region_init_ram(sram2, NULL, "linkedsemi_c.sram2",
                           linkedsemi_c_memmap[LINKEDSEMI_C_SRAM2].size,
                           &error_fatal);
    memory_region_add_subregion(system_memory,
                                linkedsemi_c_memmap[LINKEDSEMI_C_SRAM2].base,
                                sram2);

    /* Register AXI2SRAM */
    MemoryRegion *axi2sram = g_new(MemoryRegion, 1);
    memory_region_init_ram(axi2sram, NULL, "linkedsemi_c.axi2sram",
                           linkedsemi_c_memmap[LINKEDSEMI_C_AXI2SRAM].size,
                           &error_fatal);
    memory_region_add_subregion(system_memory,
                                linkedsemi_c_memmap[LINKEDSEMI_C_AXI2SRAM].base,
                                axi2sram);

    /* Register DRAM */
    memory_region_add_subregion(system_memory,
                                linkedsemi_c_memmap[LINKEDSEMI_C_DRAM].base,
                                machine->ram);

    /* Create interrupt controller based on aia_type */
    DeviceState *plic;
    plic_hart_config = riscv_plic_hart_config_string(smp_cpus);
    plic = sifive_plic_create(linkedsemi_c_memmap[LINKEDSEMI_C_PLIC].base,
        plic_hart_config, smp_cpus, 0,
        LINKEDSEMI_C_PLIC_NUM_SOURCES,
        LINKEDSEMI_C_PLIC_NUM_PRIORITIES,
        LINKEDSEMI_C_PLIC_PRIORITY_BASE,
        LINKEDSEMI_C_PLIC_PENDING_BASE,
        LINKEDSEMI_C_PLIC_ENABLE_BASE,
        LINKEDSEMI_C_PLIC_ENABLE_STRIDE,
        LINKEDSEMI_C_PLIC_CONTEXT_BASE,
        LINKEDSEMI_C_PLIC_CONTEXT_STRIDE,
        linkedsemi_c_memmap[LINKEDSEMI_C_PLIC].size);
    g_free(plic_hart_config);
    for (i = 0; i < ARRAY_SIZE(irqs); i++) {
        irqs[i] = qdev_get_gpio_in(DEVICE(plic), i);
    }
    /* Create ACLINT / CLINT based on aclint_type */
    riscv_aclint_swi_create(
        linkedsemi_c_memmap[LINKEDSEMI_C_CLINT].base, 0,
        smp_cpus, false, 0);
    riscv_aclint_swi_create(
        linkedsemi_c_memmap[LINKEDSEMI_C_CLINT].base + 0xC000,
        0, smp_cpus, true, 0x1000);
    riscv_aclint_mtimer_create(
        linkedsemi_c_memmap[LINKEDSEMI_C_CLINT].base + 0x4000,
        RISCV_ACLINT_DEFAULT_MTIMER_SIZE,
        0, smp_cpus, RISCV_ACLINT_DEFAULT_MTIMECMP,
        RISCV_ACLINT_DEFAULT_MTIME,
        LINKEDSEMI_C_ACLINT_DEFAULT_TIMEBASE_FREQ, true);
    riscv_aclint_mtimer_create(
        linkedsemi_c_memmap[LINKEDSEMI_C_CLINT].base + 0xD000,
        0x3000, 0, smp_cpus, RISCV_ACLINT_DEFAULT_MTIMECMP,
        UINT32_MAX, LINKEDSEMI_C_ACLINT_DEFAULT_TIMEBASE_FREQ,
        false);

    csky_uart_create(linkedsemi_c_memmap[LINKEDSEMI_C_UART12].base,
                    irqs[LINKEDSEMI_C_UART12_IRQ], NULL, serial_hd(0));

    /*
     * DWC SSI controllers (fwqspi + spi0..spi2).  The helper creates and
     * maps each one, ORs the nine SSI interrupt outputs onto the single
     * PLIC line and names the bus "spi.<id>".
     */
    DeviceState *fwspi = NULL;

    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_spis); i++) {
        DeviceState *spi = linkedsemi_dwc_ssi_create(
            linkedsemi_c_memmap[linkedsemi_c_spis[i].memmap_idx].base,
            irqs[linkedsemi_c_spis[i].irq],
            NULL, linkedsemi_c_spis[i].num_cs, i);

        if (i == 0) {
            fwspi = spi;
        }
    }

    /* The boot flash is soldered to fwqspi CS0; content from -drive if=mtd */
    SSIBus *fwspi_bus = (SSIBus *)qdev_get_child_bus(fwspi, "spi.0");
    DeviceState *fwspi_flash = qdev_new("mt35xu02gbba"); /* 256 MiB Micron MT35XU02G octal NOR */
    qdev_prop_set_uint8(fwspi_flash, "cs", 0);
    DriveInfo *fwspi_dinfo = drive_get(IF_MTD, 0, 0);
    if (fwspi_dinfo) {
        qdev_prop_set_drive_err(fwspi_flash, "drive",
                                blk_by_legacy_dinfo(fwspi_dinfo), &error_fatal);
    }
    ssi_realize_and_unref(fwspi_flash, fwspi_bus, &error_fatal);
    qdev_connect_gpio_out_named(fwspi, "cs", 0,
                                qdev_get_gpio_in_named(fwspi_flash, SSI_GPIO_CS, 0));

    /* AHB DMA: Synopsys DW_ahb_dmac (8 channels, 8 handshake interfaces;
     * only 0/1 are wired so far, to the FWSPI TX/RX) */
    DeviceState *ahb_dma = qdev_new("dw_dma_sw_ahb");
    qdev_prop_set_uint32(ahb_dma, "num-hs-if", 8);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(ahb_dma), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(ahb_dma), 0,
                    linkedsemi_c_memmap[LINKEDSEMI_C_AHB_DMA].base);
    sysbus_connect_irq(SYS_BUS_DEVICE(ahb_dma), 0,
                       irqs[LINKEDSEMI_C_AHB_DMA_IRQ]);
    sysbus_connect_irq(SYS_BUS_DEVICE(ahb_dma), 1,
                       irqs[LINKEDSEMI_C_AHB_DMA_IRQ]);

    /* Wire the FWSPI TX/RX DMA handshakes to AHB DMA interfaces 0/1 */
    dma_handshake_connect(ahb_dma, 0, fwspi,
                          "dma-tx-req", "dma-tx-single", NULL,
                          "dma-tx-ack", NULL);
    dma_handshake_connect(ahb_dma, 1, fwspi,
                          "dma-rx-req", "dma-rx-single", NULL,
                          "dma-rx-ack", NULL);

    /* AXI DMA: Synopsys DW_axi_dmac (8 channels, 8 handshake interfaces;
     * none wired so far) */
    DeviceState *axi_dma = qdev_new("dw_dma_sw_axi");
    qdev_prop_set_uint32(axi_dma, "num-hs-if", 8);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(axi_dma), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(axi_dma), 0,
                    linkedsemi_c_memmap[LINKEDSEMI_C_AXI_DMA].base);
    sysbus_connect_irq(SYS_BUS_DEVICE(axi_dma), 0,
                       irqs[LINKEDSEMI_C_AXI_DMA_IRQ]);
    sysbus_connect_irq(SYS_BUS_DEVICE(axi_dma), 1,
                       irqs[LINKEDSEMI_C_AXI_DMA_IRQ]);

    sifive_test_create(linkedsemi_c_memmap[LINKEDSEMI_C_TEST].base);

    /* Create the RGMII0 and SGMII0 controllers (same DWMAC IP) */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_gmacs); i++) {
        const LinkedsemiCGmac *gmac = &linkedsemi_c_gmacs[i];

        s->gmacs[i] = linkedsemi_dwmac_create(
            linkedsemi_c_memmap[gmac->memmap_idx].base,
            irqs[gmac->irq], gmac->alias);
    }

    /*
     * Linkedsemi I2C controllers (16 identical instances).
     *
     * The machine only owns the controllers: the buses are exposed as
     * i2c.0..i2c.15 and board devices are attached by the user, e.g.
     *
     *   -device at24c-eeprom,bus=i2c.0,address=0x50,rom-size=32768
     *
     * Their device-tree nodes come with the board DTB (-dtb), which also
     * describes the IPMB/MCTP endpoints; they are not synthesized here.
     */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_i2cs); i++) {
        linkedsemi_i2c_create(
            linkedsemi_c_memmap[linkedsemi_c_i2cs[i].memmap_idx].base,
            irqs[linkedsemi_c_i2cs[i].irq], NULL, i);
    }

    /* Linkedsemi I3C SDR-only controllers (16 identical instances) */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_i3cs); i++) {
        linkedsemi_i3c_create(
            linkedsemi_c_memmap[linkedsemi_c_i3cs[i].memmap_idx].base,
            irqs[linkedsemi_c_i3cs[i].irq], NULL, i);
    }

    /* Linkedsemi RTC */
    linkedsemi_rtc_create(linkedsemi_c_memmap[LINKEDSEMI_C_RTC].base,
                          irqs[LINKEDSEMI_C_RTC_IRQ]);

    /* Linkedsemi FAN_PWM: 16 channels, one shared interrupt (PLIC 129) */
    linkedsemi_pwm_create(linkedsemi_c_memmap[LINKEDSEMI_C_PWM].base,
                          irqs[LINKEDSEMI_C_PWM_IRQ]);

    /* Linkedsemi FAN_TACH ("cap"): 16 channels, one shared interrupt(PLIC 130) */
    linkedsemi_tach_create(linkedsemi_c_memmap[LINKEDSEMI_C_CAP].base,
                           irqs[LINKEDSEMI_C_CAP_IRQ]);

    /* Linkedsemi ADC0/1/2 at 0x6050B000/0x6050C000/0x6050D000 */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_adcs); i++) {
        linkedsemi_adc_create(
            linkedsemi_c_memmap[linkedsemi_c_adcs[i].memmap_idx].base,
            irqs[linkedsemi_c_adcs[i].irq]);
    }

    /* Linkedsemi JTAGM0/1 and their TAP peers */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_jtagms); i++) {
        linkedsemi_c_jtagm_create(
            machine,
            linkedsemi_c_memmap[linkedsemi_c_jtagms[i].memmap_idx].base,
            irqs[linkedsemi_c_jtagms[i].irq]);
    }

    /* Linkedsemi GPIO controller at 0xA0003000, ext0/ext1 on PLIC 140/139 */
    s->gpio0 = linkedsemi_gpio_create(
        linkedsemi_c_memmap[LINKEDSEMI_C_GPIO0].base,
        irqs[LINKEDSEMI_C_GPIO0_EXT0_IRQ],
        irqs[LINKEDSEMI_C_GPIO0_EXT1_IRQ]);

    /* Linkedsemi WDT: WDT0 (cpu0_sys) and WDT7 (monitors the C908 core) */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_wdts); i++) {
        linkedsemi_wdt_create(
            linkedsemi_c_memmap[linkedsemi_c_wdts[i].memmap_idx].base,
            irqs[linkedsemi_c_wdts[i].irq]);
    }

    /* USB host controllers: USB 3.0 pair (usb300/301) + USB 2.0 pair */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_usbs); i++) {
        int idx = linkedsemi_c_usbs[i].memmap_idx;

        linkedsemi_c_usb_create(linkedsemi_c_memmap[idx].base,
                                linkedsemi_c_memmap[idx].size,
                                irqs[linkedsemi_c_usbs[i].irq],
                                linkedsemi_c_usbs[i].u2_ports,
                                linkedsemi_c_usbs[i].u3_ports);
    }

    /* Virtual USB controllers */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_vusbs); i++) {
        linkedsemi_vusb_create(
            linkedsemi_c_memmap[linkedsemi_c_vusbs[i].memmap_idx].base,
            irqs[linkedsemi_c_vusbs[i].irq]);
    }

    /* eMMC: Synopsys DWC_mshc SDHCI controller with soldered card */
    linkedsemi_c_emmc_create(linkedsemi_c_memmap[LINKEDSEMI_C_EMMC].base,
                             linkedsemi_c_memmap[LINKEDSEMI_C_EMMC].size,
                             irqs[LINKEDSEMI_C_EMMC_IRQ],
                             s->emmc_boot_partition_size);

    /* SD slot: same DWC_mshc, removable 4-bit card on '-drive if=sd,index=1' */
    linkedsemi_c_sd_create(linkedsemi_c_memmap[LINKEDSEMI_C_SD0].base,
                           linkedsemi_c_memmap[LINKEDSEMI_C_SD0].size,
                           irqs[LINKEDSEMI_C_SD0_IRQ]);

    /*
     * SGPIO masters plus the monitor that snoops each one.  The masters are
     * created first so a monitor can be wired to the instance it observes
     * (monitor0 <- MST0, monitor1 <- MST1).
     */
    {
        DeviceState *sgpio_mst[ARRAY_SIZE(linkedsemi_c_sgpios)];

        for (i = 0; i < ARRAY_SIZE(linkedsemi_c_sgpios); i++) {
            sgpio_mst[i] = linkedsemi_sgpio_create(
                linkedsemi_c_memmap[linkedsemi_c_sgpios[i].memmap_idx].base,
                irqs[linkedsemi_c_sgpios[i].irq], i);
        }

        for (i = 0; i < ARRAY_SIZE(linkedsemi_c_sgpios); i++) {
            DeviceState *mon = linkedsemi_sgpio_monitor_create(
                linkedsemi_c_memmap[
                    linkedsemi_c_sgpios[i].mon_memmap_idx].base,
                irqs[linkedsemi_c_sgpios[i].mon_irq], i);

            linkedsemi_sgpio_set_monitor(sgpio_mst[i], mon);
        }
    }

    /* NIST TRNG: one instance, one interrupt (PLIC 142) */
    linkedsemi_trng_create(linkedsemi_c_memmap[LINKEDSEMI_C_TRNG].base,
                           irqs[LINKEDSEMI_C_TRNG_IRQ]);

    /* OTBN: one instance, done interrupt on PLIC 138 */
    linkedsemi_otbn_create(linkedsemi_c_memmap[LINKEDSEMI_C_OTBN].base,
                           irqs[LINKEDSEMI_C_OTBN_IRQ]);

    /* Stub the SoC devices that are described by the DTS but not modelled */
    for (i = 0; i < ARRAY_SIZE(linkedsemi_c_unimplemented); i++) {
        create_unimplemented_device(linkedsemi_c_unimplemented[i].name,
                                    linkedsemi_c_unimplemented[i].base,
                                    linkedsemi_c_unimplemented[i].size);
    }

    /* load/create device tree */
    if (machine->dtb) {
        machine->fdt = load_device_tree(machine->dtb, &s->fdt_size);
        if (!machine->fdt) {
            error_report("load_device_tree() failed");
            exit(1);
        }
    } else {
        create_fdt(s, linkedsemi_c_memmap, machine->ram_size,
                    machine->kernel_cmdline);
    }

    const char *firmware_name = riscv_default_firmware_name(&s->soc);

    (void) riscv_find_and_load_firmware(machine, firmware_name, LS_FW_ADDR, NULL);
    if (machine->kernel_filename) {
        kernel_entry = riscv_load_kernel(machine, &s->soc,
                                            LS_KERNEL_ADDR, true, NULL);
        s->soc.harts[0].env.elf_start = kernel_entry;
    }
    riscv_load_fdt(LS_FDT_ADDR, machine->fdt);
    riscv_setup_rom_reset_vec(machine, &s->soc,
                                LS_ZSB_ADDR,
                                linkedsemi_c_memmap[LINKEDSEMI_C_SRAM0].base,
                                linkedsemi_c_memmap[LINKEDSEMI_C_SRAM0].size,
                                kernel_entry, LS_FDT_ADDR);
}


static void linkedsemi_c_get_emmc_boot_partition_size(Object *obj, Visitor *v,
                                                      const char *name,
                                                      void *opaque,
                                                      Error **errp)
{
    RISCVLinkedsemiCState *s = RISCV_LINKEDSEMI_C_MACHINE(obj);
    uint64_t value = s->emmc_boot_partition_size;

    visit_type_uint64(v, name, &value, errp);
}

static void linkedsemi_c_set_emmc_boot_partition_size(Object *obj, Visitor *v,
                                                      const char *name,
                                                      void *opaque,
                                                      Error **errp)
{
    RISCVLinkedsemiCState *s = RISCV_LINKEDSEMI_C_MACHINE(obj);
    uint64_t value;

    if (!visit_type_uint64(v, name, &value, errp)) {
        return;
    }
    s->emmc_boot_partition_size = value;
}

static void linkedsemi_c_class_init(ObjectClass *oc, void *data)
{
    MachineClass *mc = MACHINE_CLASS(oc);

    mc->desc = "RISC-V linkedsemi_c";
    mc->default_ram_id = "riscv.linkedsemi_c.dram";
    mc->init = linkedsemi_c_init;
    mc->max_cpus = 16; /* hardcoded limit in BBL */
    mc->default_cpu_type = RISCV_CPU_TYPE_NAME("c908v");
    mc->default_ram_size = 4 * GiB;

    object_class_property_add(oc, "emmc-boot-partition-size", "uint64",
                              linkedsemi_c_get_emmc_boot_partition_size,
                              linkedsemi_c_set_emmc_boot_partition_size,
                              NULL, NULL);
    object_class_property_set_description(oc, "emmc-boot-partition-size",
                                          "Size in bytes of each eMMC boot "
                                          "partition (0 disables them)");
}

static const TypeInfo linkedsemi_c_type = {
    .name = MACHINE_TYPE_NAME("linkedsemi_c"),
    .parent = TYPE_MACHINE,
    .class_init = linkedsemi_c_class_init,
    .instance_size = sizeof(RISCVLinkedsemiCState)
};

static void linkedsemi_c_machine_init(void)
{
    type_register_static(&linkedsemi_c_type);
}

type_init(linkedsemi_c_machine_init)

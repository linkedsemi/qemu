## SD 卡控制器 / SD slot（`hw/sd/sdhci.c`，`sysbus-sdhci`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**，控制器本体**复用 QEMU 通用 SDHCI 模型**（`sysbus-sdhci`），
> 与 eMMC 实例是同一 IP 的两个实例。机器侧只有接线
> （`hw/riscv/linkedsemi_c.c` 的 `linkedsemi_c_sd_create()`）。
>
> | 项 | 值 |
> |----|----|
> | 窗口 | `0x0120_4000`–`0x0120_7FFF`（16 KiB，AHB `CPU0_SYS`） |
> | 中断 | `pipe_sd_intr` = **56**（`pipe_sys` 域；e906 列 70） |
> | FDT 节点 | `/soc/sd0@1204000`（`0x0120_4000`），`compatible = "snps,dwcmshc-sdhci"`、`"thead,th1520-dwcmshc"`；`aliases` 里 `mmc0` = eMMC、`mmc1` = 本槽 |

### 手册信息（UM §3.40）

寄存器 **83 个 / 447 个字段**。

手册 p.16（§1 概述）声明的特性：

- SD Memory Card **v6.00**、SDIO **v4.10**、SD Host Controller **v4.20**、**eMMC v5.1**
- 最大 **2 TB** 卡
- **4-bit** SD/SDIO/eMMC + **8-bit** eMMC
- **Data Buffer depth 512**
- **Integrate DMA controller**、**Independent interrupt**
- **High Speed SDR**

### 和 eMMC 是同一个 IP（Synopsys DWC_mshc）

寄存器名字与分组完全对得上 SDHCI + DWC 扩展，所以两者用同一个 QEMU 模型：

两个决定行为的只读值：

- `HOST_CNTRL_VERS`(0x0FE) = **`0x0005`** → `SPEC_VERSION_NUM = 5`（SD Host v4.20）、
  `VENDOR_VERSION_NUM = 0`（§3.40.2.52）
- `CAPABILITIES1`(0x40) 复位值 = **`0x2769_0A8A`**（§3.40.2.28）：

| 字段 | 值 | 含义 |
|------|----|------|
| `SLOT_TYPE[31:30]` | 0 | **可插拔 SD 槽** |
| `ASYNC_INT_SUPPORT[29]` | 1 | 异步中断 |
| `SYS_ADDR_64_V3/V4[28:27]` | 0/0 | 只支持 32 位地址 |
| `VOLT_18/30/33[26:24]` | 1/1/1 | 三种电压 |
| `SUS_RES_SUPPORT[23]` | 0 | 不支持挂起/恢复 |
| `SDMA[22]` / `HIGH_SPEED_S[21]` / `ADMA2[19]` | 1/1/1 | |
| `Embedded_8_BIT[18]` | 0 | 4-bit 槽 |
| `MAX_BLK_LEN[17:16]` | 0b01 | 最大块 1024 B |
| `BASE_CLK_FREQ[15:8]` | **0x0A** | **10 MHz**（见待确认 1） |
| `TOUT_CLK_UNIT[7]` / `TOUT_CLK_FREQ[5:0]` | 1 / 0x0A | 超时时钟 10 MHz |

`CAPABILITIES2`(0x44) 复位值：`ADMA3_SUPPORT=1`、`USE_TUNING_SDR50=1`、
`DRV_TYPEA/C/D=1`、`DDR50/SDR104/SDR50=1`，其余 0（§3.40.2.29, p.4808）。

### 实现方式

```c
/* hw/riscv/linkedsemi_c.c */
qdev_prop_set_uint8(sdhci, "sd-spec-version", 3);
qdev_prop_set_uint64(sdhci, "capareg", LINKEDSEMI_C_SD0_CAPAB /* 0x07690a8a */);
sysbus_mmio_map(..., sd_base);  sysbus_connect_irq(..., 0, irqs[56]);
create_unimplemented_device("linkedsemi_c.sd0-vendor", base + 0x100, size - 0x100);
/* 卡：drive_get(IF_SD, 0, 1) → TYPE_SD_CARD → sdhci 的 "sd-bus" */
```

- QEMU 的 SDHCI 只解码前 **0x100** 字节，所以 `0x100–0x3FFF` 用
  `create_unimplemented_device` 围起来：CQ 块、DWC 厂商块、`EMBEDDED_CTRL`
  读到 **0**、写被忽略 → guest 因此**不会启用**模型没有的功能。
- 卡从**第二个** `-drive if=sd` 取（index 1），eMMC 占 index 0；没有 `-drive`
  时插槽为空（`PSTATE.CARD_INSERTED = 0`）。

FDT 里两个 DWC_mshc 实例分别叫 `mmc@92000000`（eMMC）和 **`sd0@1204000`**（SD 槽），
并写了 `aliases`：

```dts
aliases {
    mmc0 = "/soc/mmc@92000000";   /* 板载 eMMC  -> /dev/mmcblk0 */
    mmc1 = "/soc/sd0@1204000";    /* SD 槽       -> /dev/mmcblk1 */
};
```

这样两个同 IP 的控制器在 guest 里编号固定，不受 probe 顺序影响
（`sdhci-of-dwcmshc` 按 `compatible` 绑定，节点名只影响可读性）。

### 与手册的三处差异（有意为之，qtest 里已钉住）

| 项 | 手册 | 模型 | 原因 |
|----|------|------|------|
| `HOST_CNTRL_VERS` | `0x0005`（v4.20） | **`0x2402`（vendor `0x24` + v3.00）** | `sdhci_init_readonly_registers()` 只接受 `sd_spec_version` 2/3，传 4 直接报错；`HCVER = (vendor<<8) \| (spec-1)`，vendor 字节固定为 QEMU 的 `SDHC_HCVER_VENDOR = 0x24`（手册该字段是 `0x0`，模型改不了） |
| `CAPABILITIES1.ASYNC_INT` | 1 | **0** | QEMU 的 sdhci 没有异步中断（`sdhci_check_capareg()` 自己把它列为不支持） |
| `CAPABILITIES2` | SDR50/SDR104/DDR50/ADMA3 = 1 | **全 0** | QEMU 不实现 UHS-I 调优与 ADMA3；清掉后 guest 落在 **4-bit High Speed**，正是模型完全支持的模式 |

### 未建模

| 功能 | 位置 | 现状 |
|------|------|------|
| Command Queue（CQ/HS400 用） | `0x180–0x1DC` | 围栏，读 0 |
| DWC 厂商块（`MSHC_CTRL` 等） | `0x508–0x544` | 围栏，读 0 |
| 共享总线控制 | `0xF6C` | 围栏，读 0 |
| UHS-I（SDR50/SDR104/DDR50、调优、1.8V 切换） | CAP2 | 不 advertise |
| ADMA3 | CAP2 bit27 | 不 advertise |
| SDIO 功能 | — | 无 SDIO 卡模型（QEMU 只有 SD memory card / eMMC） |

### 待确认（6 项；设计人员未确认，当前按手册建模）

| # | 问题 | 当前取值 | 影响 |
|---|------|----------|------|
| 1 | `CAPABILITIES1.BASE_CLK_FREQ` 到底是多少？手册复位值 **0x0A = 10 MHz**，但 CAP2 声称支持 SDR104（需 208 MHz），10 MHz 连 High Speed 50 MHz 都跑不满 | 按手册 **0x0A** | 改这一项要同步改 `LINKEDSEMI_C_SD0_CAPAB` 的 [15:8] 与 qtest 期望值 |
| 2 | 是否应 advertise UHS-I / ADMA3？手册 CAP2 声明支持，但特性列表（p.16）只提 High Speed SDR | **不 advertise** | 要支持需扩展 QEMU 的 sdhci（调优 / ADMA3） |
| 3 | Command Queue（`0x180`）现场是否使用？ | 不建模（读 0） | 要用需扩展 sdhci 模型 |
| 4 | DWC 厂商块 `0x508–0x544`、`EMBEDDED_CTRL 0xF6C` 是否需建模？ | 不建模（读 0） | `sdhci-of-dwcmshc` 会读 `MSHC_CTRL`，读 0 一般可跑 |
| 5 | 特性列表的"内置 DMA"指控制器内部 SDMA/ADMA，还是旁边 `0x0120_0000` 的 `dma0_s`（§3.15，已建模为 `dw_dma_sw_ahb`）？ | 按"内部 SDMA/ADMA2"理解（sdhci 已实现） | 若真要经 `dma0_s` 需另接线 |
| 6 | SD 槽的 card-detect / write-protect 接法？厂商 pinctrl 有 `sd0_cdn`（CD）、**没有** `sd0_wp`，但 DTS 没绑 GPIO | FDT 用 `broken-cd` + `disable-wp` | 若 CD 真接 GPIO，应改 `cd-gpios` |

### qtest

`tests/qtest/linkedsemi-sd-test.c`（6 个用例）：

| 用例 | 覆盖 |
|------|------|
| `version-capabilities` | `HCVER = 0x2402`、CAP1 = `0x07690a8a` 整字比对；CAP1 各字段（可插拔 4-bit、HS、SDMA、ADMA2、3.3/3.0/1.8V、`BASE_CLK=0x0A`、ASYNC_INT 清 0）；CAP2 = 0；只读 |
| `vendor-window-fenced` | `0x180 / 0x184 / 0x508 / 0xF6C` 读 0、写忽略；窗口最后一字也读 0 |
| `registers-reset` | `BLOCKSIZE` 低 12 位；`ARGUMENT` 读写；`SWRST=1` 清命令状态 |
| `card-detect` | 无 `-drive` → 无卡；带 `-drive if=sd,index=1` → `PSTATE.CARD_INSERTED=1` |
| `command-complete-irq` | `CMD0` 完成 → PLIC 56 置位；写 1 清 → 撤销 |
| `block-io` | 完整 SD 初始化（CMD0/8/55/41/2/3/9/7/16）+ `CMD17`/`CMD24` 单块读写，并核对**后端镜像文件**内容 |

### 用法

```bash
truncate -s 16M sd.img          # QEMU 的 sd-card 模型是 SDSC，按字节寻址
qemu-system-riscv64 -M linkedsemi_c ... \
    -drive if=sd,index=1,file=sd.img,format=raw
```

eMMC 是 `mmc0` → `/dev/mmcblk0`；SD 槽是 `mmc1` → `/dev/mmcblk1`（FDT 里写了
`aliases`，与 probe 顺序无关）。


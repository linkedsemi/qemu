## USB 2.0 主机控制器（xHCI，`hw/usb/hcd-xhci.c`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**，控制器本体**复用 QEMU 通用 xHCI 模型**（`sysbus-xhci`），
> 机器侧只有接线（`hw/riscv/linkedsemi_c.c` 的 `linkedsemi_c_usb_create()`）。
> 当前接入两个 **USB2.0-only** 核：`usb2p00_s` `0x9420_0000` / PLIC **67**、
> `usb2p01_s` `0x9428_0000` / PLIC **66**；FDT 节点 `usb@94200000` / `usb@94280000`
> （`compatible = "generic-xhci"`）。实测两个 root hub 正常起来，
> `-device usb-storage` 的 U 盘可识别、格式化、挂载、读写，QMP 热插拔可用。

### 手册特性（UM §1.2 p.17、§3.34 p.4023–4143）

- 符合 USB 2.0（Low / Full / High-Speed，最高 480 Mbps），兼容 USB 1.1；
- 符合 **xHCI 1.1**；
- 内置 DMA 控制器，寄存器走 AXI 从口，数据通过 M-Bus 直接访存；
- 支持 Virtual Hub 特性。

### 这是什么 IP：Synopsys DWC_usb3（USB 2.0-only 模式）

手册没有直说 IP 名字，但 §3.34 的寄存器集合无歧义：

| 证据 | 位置 | 内容 |
|------|------|------|
| `CAPLENGTH` 低 16 位 | p.4023 | `HCIVERSION = 0x110`（xHCI 1.1）、`CAPLENGTH = 0x20` |
| `HCSPARAMS1` | p.4023 | `MAXPORTS = 1`、`MAXINTRS = 1`、`MAXSLOTS = 0x40` |
| 端口数说明 | p.4024 | `MAXPORTS = LS_USB3_HOST_NUM_U2_ROOT_PORTS + LS_USB3_HOST_NUM_U3_ROOT_PORTS`，并注明 **"In USB 2.0-only mode, the `host_num_u3_port` signal is zero."** |
| `GHWPARAMS3` | p.4066 | `SSPHY_INTERFACE[1:0] = 0x0`（无 SS PHY）、`HSPHY_INTERFACE[3:2] = 0x1`（UTMI+）、`HSPHY_DWIDTH[7:6] = 0x2`（16 bit）、`NUM_EPS[17:12] = 0x20` |
| 全局寄存器块 | p.4027–4098 | `GSBUSCFG0/1`、`GCTL`、`GSTS`、`GSNPSID`、`GHWPARAMS0-8`、`GUSB2PHYCFG`、`GUSB3PIPECTL`、`GTXFIFOSIZ`、`GEVNT*`……偏移 `0xC100` 起 |
| 字段命名 | p.4065 起 | 全部带 `LS_USB3_` 前缀，并注明 "refer to `<workspace>/src/LS_usb3_params.v`" |

也就是说：**寄存器面 = 标准 xHCI（低 16 KiB）+ Synopsys 全局块（`0xC100` 起）**，
后者只有 DWC3 驱动才会碰（见下文"客户机侧"）。

### 实例、地址与中断（p.33、p.41、§3.1.14 p.534–551）

SoC 里有 **4 个 USB 核**，两两成对，都是同一个 DWC_usb3 IP 的不同配置：

| 核 | 类型 | 基址（AXI 从口窗口） | 中断名 | C908 IRQ | e906 IRQ |
|----|------|----------------------|--------|----------|----------|
| usb300 | USB3.0（1×SS + 1×U2） | `usb0_s` `0x9400_0000`（1 MiB） | `periph_usb300_intr` | **65** | 79 |
| usb301 | USB3.0（1×SS + 1×U2） | `usb1_s` `0x9410_0000`（1 MiB） | `periph_usb301_intr` | 64 | 78 |
| usb200 | **USB2.0-only**（1×U2） | `usb2p00_s` `0x9420_0000`（512 KiB） | `periph_usb200_intr` | **67** | 81 |
| usb201 | **USB2.0-only**（1×U2） | `usb2p01_s` `0x9428_0000`（512 KiB） | `periph_usb201_intr` | **66** | 80 |

旁证（说明确实是"每核一份"而不是一个核拆成几段窗口）：

- `periph_sys_cfg`（`0x9600_0000`）里每个核一套独立 glue 寄存器
  （`usb200_ctrl 0x4` / `usb200_axi_ctrl 0x8` / `usb200_utmi_reg 0xc` /
  `usb200_debug_sig_sel 0x10`，`usb201_*` `0x14–0x20`，`usb300_*` `0x24–0x38`，
  `usb301_*` `0x40–0x54`，§3.1.14.2–23）；
- 每个核有独立的时钟门控/分频：`usb200_utmi_clk_clk_cg0_reg (0xf0)`、
  `usb201_utmi_clk_clk_cg0_reg (0xf8)`、`usb200_ref_clk_clk_deglitch_sw2_reg (0x158)`、
  `usb200_axi_clk_clk_cg0_1_reg_mux` / `usb201_axi_clk_clk_cg0_2_reg_mux`；
- `usb200_cfg_host_num_u2_port` 与 `usb201_cfg_host_num_u2_port` 各自独立，
  是每个核自己的端口数 strap。

> 手册这里**不自洽**：p.9 的框图在 `periph_sys` 下只画了 `USB0` / `USB1` 两个方块，
> 全文也没有"两个 USB2.0 控制器"这样的表述。上面"2 个 USB2.0 + 2 个 USB3.0"是
> 由**地址窗口 + 中断线 + per-instance 寄存器/时钟**推出来的（证据充分但非明示），
> 已记入文末"未决问题"。

### 寄存器映射

xHCI 标准部分（低 16 KiB，手册 §3.34.2.1–2.8 与 xHCI 1.1 一致）：

| 偏移 | 名称 | 手册复位值 | QEMU 模型值 | 说明 |
|------|------|-----------|-------------|------|
| `0x000` | `CAPLENGTH` | `HCIVERSION=0x110`, `CAPLENGTH=0x20` | `0x0100_0040` | 见偏差表 |
| `0x004` | `HCSPARAMS1` | `MAXPORTS=1`, `MAXINTRS=1`, `MAXSLOTS=0x40` | `0x0200_0140` | `MAXPORTS` 有意不同 |
| `0x008` | `HCSPARAMS2` | `ERSTMAX=0xf`, `IST=1` | `0x0000_000f` | 位序不同 |
| `0x00c` | `HCSPARAMS3` | `0` | `0` | |
| `0x010` | `HCCPARAMS1` | 见 p.4025 | `0x0008_7001` | 64 位地址 + 8 条 primary stream |
| `0x014` | `DBOFF` | 见 p.4026 | `0x2000` | doorbell 数组 |
| `0x018` | `RTSOFF` | 见 p.4026 | `0x1000` | runtime 寄存器 |
| `0x01c` | `HCCPARAMS2` | 见 p.4027 | — | 扩展能力 |
| `0x040`+ | 运行寄存器 | — | `USBCMD`/`USBSTS`/`PAGESIZE`/`CRCR`/`DCBAAP`/`CONFIG` | 复位后 `USBCMD=0`、`USBSTS.HCH=1`、`PAGESIZE=1` |
| `0x440`+`0x10×(n−1)` | `PORTSC[n]` | — | 复位值 `0x200` | 只有 `PP=1`，`CCS=0` |
| `0x1000`+ | runtime / interrupter | — | 1 个 interrupter | `numintrs=1` |
| `0x2000`+ | doorbell | — | 65 项 | `MAXSLOTS+1` |

Synopsys 全局块（`0xC100`–`0xD0xx`，手册 §3.34.2.9–2.143）：`GSBUSCFG0/1`、
`GTXTHRCFG`/`GRXTHRCFG`、`GCTL (0xC110)`、`GPMSTS`、`GSTS`、`GUCTL1`、
**`GSNPSID (0xC120)`**、`GGPIO`、`GUID`、`GUCTL`、`GHWPARAMS0-8`、
`GUSB2PHYCFG[0] (0xC200)`、`GUSB2I2CCTL`、`GUSB2PHYACC_ULPI`、`GUSB3PIPECTL[0]`、
`GTXFIFOSIZ0-3`、`GRXFIFOSIZ0-2`、`GEVNTADRLO/HI`、`GEVNTSIZ`、`GEVNTCOUNT`、
device 模式的 `DCFG`/`DCTL`/`DEVTEN`/`DSTS`/`DGCMD`/`DEPCMD[0..7]`、`DALEPENA`、
`EP1..15_NEW_MAP0/1`，以及 USB3 相关的 `LU1LFPSRXTIM`/`LINK_SETTINGS`/`LLUCTL`。
**这一整块模型不实现**（见偏差表）。

### 实现方式（`hw/riscv/linkedsemi_c.c`）

控制器本体是 QEMU 现成的 xHCI 模型，机器侧只做实例化：

```c
static void linkedsemi_c_usb_create(hwaddr base, hwaddr size, qemu_irq irq)
{
    DeviceState *usb = qdev_new(TYPE_XHCI_SYSBUS);   /* "sysbus-xhci" */

    qdev_prop_set_uint32(usb, "p2", 2);      /* USB2 端口数，见下文 */
    qdev_prop_set_uint32(usb, "p3", 0);      /* 无 SuperSpeed 端口 */
    qdev_prop_set_uint32(usb, "slots", 64);  /* 手册 MAXSLOTS = 0x40 */
    qdev_prop_set_uint32(usb, "intrs", 1);   /* 手册 MAXINTRS = 1 */
    ...
    create_unimplemented_device(fence_name, base + XHCI_LEN_REGS,
                                size - XHCI_LEN_REGS);
}
```

- `linkedsemi_c_usbs[]` 表驱动（`{memmap_idx, irq}`），加一行就多一个实例；
- 顶层窗口按手册给足 512 KiB，但模型只解码低 16 KiB，其余用
  `create_unimplemented_device()` 兜住（读 0、写忽略），避免未分配内存访问；
- PLIC 上只有一条中断线（`MAXINTRS=1`），`sysbus_connect_irq()` 直接接。

### 与手册的差异

| 项 | 手册 | 模型 | 原因 |
|----|------|------|------|
| `CAPLENGTH` | `0x20`（p.4023） | `0x40` | QEMU 的 `LEN_CAP` 固定 0x40，运行寄存器整体后移 0x20；Linux 用 `CAPLENGTH` 定位，因此无感 |
| `HCIVERSION` | `0x110`（xHCI 1.1） | `0x0100` | `hw/usb/hcd-xhci.c:2747` 硬编码；内核只在 `hci version 0x100` 这行日志里体现 |
| `MAXPORTS` | 1（p.4023） | **2** | 见下文"坑 2"：QEMU 会为"最后一个空闲端口"自动串一个 USB 1.1 hub，单端口时所有设备只能跑 12 Mb/s |
| `MAXSLOTS` | `0x40` | `64` ✅ | 显式设置，否则默认值会被 `instance_init` 清成 1（坑 1） |
| `MAXINTRS` | 1 | 1 ✅ | 显式设置 |
| `HCSPARAMS2` | `ERSTMAX=0xf`, `IST=1` | `0x0000_000f`（`IST=0xf`, `ERSTMAX=0`） | QEMU 固定值；内核只按 `ERSTMAX` 分配事件环（0 → 1 段，够用） |
| DWC3 全局块 `0xC100`+ | 有（`GSBUSCFG0`…`U3RHBDBG`，§3.34.2.9–2.143） | 未实现（读 0） | 见下文"客户机侧"：内核没有 dwc3 驱动，永远不会访问 |
| UTMI/ULPI PHY | 有 | 不建模 | QEMU 从不建模 USB PHY，xHCI 直接对接设备栈 |
| device（gadget）模式 | `DCFG`/`DEPCMD` 齐全 | 无 | 需求是主机；内核里那一套是 `=m` 的私有 vusb 驱动，属另一条线 |
| Virtual Hub | `vhub_new_ep`、§3.36 `virtual_usb0/1` | 无 | 服务于 PCIe vusb/vhub（BMC 侧 gadget），与 host 侧 U 盘无关 |

### 两个 QEMU 侧的坑（都写进代码注释了）

**坑 1：`slots` 必须显式设置。**
`hw/usb/hcd-xhci-sysbus.c:87` 虽然给 `slots` 声明了默认值 `XHCI_MAXSLOTS`，但
`xhci_sysbus_instance_init()` 之后又 `object_initialize_child()` 把内嵌的
`XHCIState` 清零，`usb_xhci_init()` 再把 0 钳到 1。结果是**一个控制器只能挂 1 个
USB 设备**，内核报：

```
xhci-hcd 94280000.usb: Error while assigning device slot ID: No Slots Available Error
xhci-hcd 94280000.usb: Max number of devices this xHCI host supports is 1.
```

**坑 2：`p2` 不能照抄手册的 1。**
`hw/usb/bus.c:413` 在设备申请"总线最后一个空闲端口"时会自动创建一个 `usb-hub`
（`speedmask = LOW|FULL`，即 USB 1.1 hub）。单端口控制器因此永远把设备串在 hub 后面，
内核报 `not running at top speed; connect to a high speed hub`，实际速度掉到 12 Mb/s。
改成 `p2 = 2` 后单个设备直连根端口，480 Mb/s；需要两块盘时用 `port=1`/`port=2`
显式指定即可（`-device usb-storage,drive=d,port=2`）。

### 客户机侧（FDT 与驱动）

厂商 `ls2010-common.dtsi` 里只有一个 xHCI 节点，而且描述的是 **USB3.0 的 usb300**：

```dts
xhci0: usb@94000000 {
        compatible = "generic-xhci";
        reg = <0x0 0x94000000 0x0 0x10000>;
        interrupts = <65 4>;
        status = "disabled";        /* 板级 dtb 里覆盖为 okay */
};
```

- 用的是标准 **`generic-xhci`**（xhci-plat），**不是** `snps,dwc3`；
- 出厂内核 `CONFIG_USB_DWC3` **未设置**（`CONFIG_USB_XHCI_HCD=y` +
  `CONFIG_USB_XHCI_PLATFORM=y` + `CONFIG_USB_DWC3 is not set`），所以 DWC3 全局块
  永远不会被访问——这也是模型不需要实现它的直接理由；
- 手册 §3.34 的两个 USB2.0-only 核在厂商 DTS 里**没有节点**，QEMU 生成的 FDT
  自己补 `usb@94200000` / `usb@94280000`（`compatible = "generic-xhci"`，
  `reg` 取 64 KiB，与厂商节点的写法一致）；
- 内核里可用性：`CONFIG_USB_STORAGE=y`、`CONFIG_USB_UAS=y`、`CONFIG_SCSI=y`、
  `CONFIG_BLK_DEV_SD=y`、`CONFIG_VFAT_FS=y`、`NLS_ISO8859_1=y`、
  `CONFIG_DEVTMPFS_MOUNT=y`（插上即出现 `/dev/sda`）；但
  `CONFIG_INPUT_EVDEV` 与 `CONFIG_HIDRAW` 未设置，`usb-kbd`/`usb-mouse` 无法
  作为验收点。

### 测试

**寄存器级 qtest**：`tests/qtest/linkedsemi-usb-test.c`，6 个用例，跑
`meson test -C build --suite qtest-riscv64`（当前 17 OK）：

| 用例 | 断言 |
|------|------|
| `capability-registers` | 两个控制器都查 `CAPLENGTH`/`HCIVERSION`、`HCSPARAMS1`（= `0x0200_0140`）、`HCSPARAMS2`、`HCCPARAMS1`、`DBOFF`/`RTSOFF`、USB2 协议端口范围、`CONFIG` |
| `capability-regs-read-only` | 向 cap 寄存器写 `0xffff_ffff` 后值不变 |
| `ports-reset-state` | 每个端口 `PORTSC` 只有 `PP=1`、`CCS=0` |
| `run-stop` | 复位后 `USBSTS.HCH=1`；置 `USBCMD.RS` 后 `HCH` 清零，清 `RS` 又置位；`PAGESIZE=1` |
| `window-fence` | `info mtree` 里两个 fence 区域的名字与**精确地址范围**（`…94204000-…9427ffff`），并验证窗口内读全 0 |
| `no-spurious-irq` | 没插设备时 PLIC 上 IRQ 66/67 的 pending 位为 0 |

`HCSPARAMS1` 那一条同时锁住了 `MAXPORTS=2` / `MAXINTRS=1` / `MAXSLOTS=64`
（改回 `slots=1` 会立刻失败：`0x0200_0101 != 0x0200_0140`）。

**功能级 avocado**：`tests/avocado/machine_riscv_linkedsemi.py` 的 `LinkedsemiUsb`：

```
 (1/2) LinkedsemiUsb.test_usb_storage:  PASS
 (2/2) LinkedsemiUsb.test_usb_hotplug:  PASS
```

- `test_usb_storage`：静态挂一块 16 MiB 镜像 → 断言两个 `xHCI Host Controller`
  与两个 root hub → `/dev/sda` 出现且 `usb-storage … USB Mass Storage device
  detected` → guest 内 `mkfs.vfat`/`mount`/写入/`umount`/重挂/读回 →
  **host 侧再打开镜像文件断言含写入的字符串**（证明数据真的穿过 xHCI DMA 落到后备文件）；
- `test_usb_hotplug`：启动时只挂 `-drive if=none`，运行中用 QMP
  `device_add`/`device_del` 插入/拔出，断言 `/dev/sda` 出现→
  `/sys/block/sda/size == 16384`（8 MiB/512，确认是那块镜像）→消失；
- 枚举比 shell prompt 晚几秒，测试在 guest 内轮询 `[ -b /dev/sda ]` 而不是固定
  sleep；标记串用 shell 变量拼（`RESULT-$R`）避免匹配到命令行回显；
- QMP 在 Python 3.14 上会因 `python/qemu/qmp/legacy.py` 的
  `asyncio.get_event_loop()` 报 *There is no current event loop*，
  测试里在 `enable_qmp=True` 时先补一个 loop（环境兼容，注释已说明）。

**手工**：

```bash
# 插一块空盘，guest 里自己格式化
qemu-system-riscv64 -M linkedsemi_c -cpu c908v -smp 4 -m 4G \
    -bios fw_dynamic.bin -kernel Image -initrd busybox.cpio \
    -append 'root=/dev/ram rdinit=/init' -nographic \
    -device loader,file=zero_stage_boot.bin,addr=0x00c03f8000 \
    -drive if=none,file=usb.img,format=raw,id=stick \
    -device usb-storage,drive=stick
# guest：
#   mkfs.vfat /dev/sda && mount /dev/sda /mnt && echo hi > /mnt/x && umount /mnt
```

调试脚本：`data-sheet/firm/probe-guest.py --qemu-arg=-drive --qemu-arg=…` 可以
自动登录 shell 并执行上面的命令。

### 数据来源与解析产物

- 手册：§1.2（p.17 特性）、§3.34（p.4023–4143 USB2.0）、§3.35（p.4144–4258
  USB3.0，用于对比）、中断表（p.31–34）、地址映射（p.41）、力度 glue 与时钟
  （§3.1.14，p.534–571）、`virtual_usb0/1`（§3.36，p.4259–4265）；
- 结构化数据：`.manual-cmu910/usb2-regs.json`、`usb2-fields.tsv`、
  `usb2-report.md`、`usb2-regs.yaml`（`scripts/manual/regparse.py --section 3.34
  --module usb2`；yaml 用 `--no-desc`）。解析得到 89 个寄存器 / 484 个字段，
  位域全覆盖校验 28/89——其余是手册把多个 `Res` 写成跨行/合并单元格，
  需要对位域逐个回原文核对；
- 固件侧证据（`data-sheet/firm/`，全部 gitignore）：`Image.config`
  （guest `/proc/config.gz` 逐字节还原）、`ls2010-common.dtsi`、
  `evb_ls2010-linux.dts`、`qemu-linkedsemi_c.dts`、启动日志。

### 实现状态

- 已接入（`linkedsemi_c_usbs[]` 表驱动）：**usb200** `0x9420_0000` / IRQ 67、
  **usb201** `0x9428_0000` / IRQ 66，`p2=2, p3=0, slots=64, intrs=1`；
- 已验证：两个 root hub（各 2 端口）、`usb-storage` 单盘/双盘（`port=1`/`port=2`）、
  FAT 往返、QMP 热插拔、寄存器级 6 个 qtest；
- 待做：

  | 项目 | 说明 |
  |------|------|
  | USB3.0 对（usb300/usb301） | `usb0_s`/`usb1_s`（各 1 MiB，IRQ 65/64）；同一套 `linkedsemi_c_usb_create()`，改 `p2=1, p3=1` 即可，但需要 USB3 设备/PHY 侧验证 |
  | DWC3 全局块 | `0xC100`–`0xD0xx` 全部读 0；只在将来把内核切到 dwc3 驱动（`snps,dwc3`）时才需要 |
  | `periph_sys_cfg` glue | `usb2xx_cfg_*`/`usb2xx_axi_ctrl`/`usb2xx_utmi_reg` 未建模（只有走厂商 glue 驱动才需要） |
  | §3.36 Virtual USB | `virtual_usb0/1`（`0x9601_2000`/`0x9601_3000`）未建模，服务于 PCIe vusb/vhub |
  | device（gadget）模式 | `DCFG`/`DEPCMD` 未实现 |
  | `HCIVERSION` | 模型报 `0x0100`，手册为 `0x110`；要一致需给 xHCI 加属性（影响所有机器，暂不动） |

### 未决问题（open questions）

| # | 问题 | 现状 |
|---|------|------|
| 1 | "两个 USB2.0 控制器"的依据 | 手册无明文实例表，p.9 框图只画 `USB0/USB1`；由 `usb2p00_s`/`usb2p01_s` 两个窗口 + 两条中断 + 两套 per-instance 寄存器/时钟推断。需硬件/原理图确认 |
| 2 | `usb200`↔`usb2p00_s` 的对应关系 | 由 `xhci0@0x9400_0000` 的 `interrupts=<65>`（= `periph_usb300_intr`）推出 `usb0_s↔usb300`，其余按同规律类推 |
| 3 | `GSNPSID (0xC120)` 复位值 | 手册该寄存器页面未取到复位值；模型不实现，故未影响 |
| 4 | `CAPLENGTH`/`HCIVERSION` 偏差是否要修 | 内核无感（用 `CAPLENGTH` 定位、只在日志里打印版本）；若要严格对齐需改公共 xHCI 模型 |
| 5 | §3.36 Virtual USB 的语义 | 7 页手册只给出"每个字段 `Read data from address 0x…, 0x8xx`"这种镜像/重定向描述，用途待确认（疑似 hypervisor 直通用） |

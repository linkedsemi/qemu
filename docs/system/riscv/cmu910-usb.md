## USB 主机控制器（xHCI，`hw/usb/hcd-xhci.c`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**，控制器本体**复用 QEMU 通用 xHCI 模型**（`sysbus-xhci`），
> 机器侧只有接线（`hw/riscv/linkedsemi_c.c` 的 `linkedsemi_c_usb_create()`）。
> 四个 DWC_usb3 核全部接入，FDT 节点均用 `compatible = "generic-xhci"`：
>
> | 核 | 窗口 | PLIC | FDT 节点 |
> |----|------|------|----------|
> | usb300（USB 3.0） | `0x9400_0000`（1 MiB） | 65 | `usb@94000000` |
> | usb301（USB 3.0） | `0x9410_0000`（1 MiB） | 64 | `usb@94100000` |
> | usb200（USB 2.0-only） | `0x9420_0000`（512 KiB） | 67 | `usb@94200000` |
> | usb201（USB 2.0-only） | `0x9428_0000`（512 KiB） | 66 | `usb@94280000` |
>
> 实测：4 个控制器 probe 成功、6 条 USB 总线（USB 3.0 每核多一条 SuperSpeed
> root hub，速率 **5000 Mb/s**）、`-device usb-storage` 的 U 盘在 HS 与 SS 端口都能
> 识别/格式化/挂载/读写，QMP 热插拔可用。

### 手册特性（UM §1.2 p.17、§3.34 p.4023–4143、§3.35 p.4144–4258）

USB 2.0 控制器：

- 符合 USB 2.0（Low / Full / High-Speed，最高 480 Mbps），兼容 USB 1.1；
- 符合 **xHCI 1.1**；内置 DMA，寄存器走 AXI 从口，数据经 M-Bus 直接访存；
- 支持 Virtual Hub 特性。

USB 3.0 控制器：

- 符合 USB 3.0，**支持 SuperSpeed Plus 与 Super/High/Full/Low 全速率**；
- 符合 xHCI 1.1；同样 AXI 寄存器接口 + M-Bus DMA 数据通路。

### 这是什么 IP：Synopsys DWC_usb3 的两种配置

手册没有直说 IP 名字，但两章的寄存器集合合起来无歧义——**同一 IP，两种参数化**：

| 证据 | USB2.0（§3.34） | USB3.0（§3.35） |
|------|-----------------|-----------------|
| `CAPLENGTH` 低 16 位 | `HCIVERSION=0x110`、`CAPLENGTH=0x20`（p.4023） | 同左（p.4144） |
| `HCSPARAMS1` | `MAXPORTS=1`、`MAXINTRS=1`、`MAXSLOTS=0x40`（p.4023） | **`MAXPORTS=2`**，其余相同（p.4144） |
| 端口构成注释 | `MAXPORTS = NUM_U2_ROOT_PORTS + NUM_U3_ROOT_PORTS`，"In USB 2.0-only mode the `host_num_u3_port` signal is zero"（p.4024） | 同一条注释，但 U3 端口非零 |
| `GHWPARAMS3.SSPHY_INTERFACE[1:0]` | **`0x0`**（无 SS PHY，p.4066） | **`0x1`（PIPE3，p.4187）** |
| `GHWPARAMS3.NUM_EPS / NUM_IN_EPS` | `0x20` / `0x10`（32 EP，p.4065） | **`0xa` / `0x5`**（10 EP，p.4186） |
| USB3 专有寄存器 | — | `GUSB3PIPECTL[0] (0xC2C0)`、`GUSB2RHBCTL[0]`、`LU1LFPSRXTIM[0] (0xD000)`、`LINK_SETTINGS[0] (0xD020)`、`LLUCTL[0] (0xD024)`、`LPTMDPDELAY[0] (0xD028)` |
| 寄存器标题数 | 142 | 112（端点少，`DEPCMD`/`EPn_NEW_MAP` 也少） |
| 全局寄存器块 | `GSBUSCFG0/1`、`GCTL`、`GSTS`、`GSNPSID`、`GHWPARAMS0-8`、`GUSB{2,3}PHYCFG`、`GTXFIFOSIZ`、`GEVNT*`……`0xC100` 起 | 同一套 |
| 字段命名 | 全部 `LS_USB3_*`，注明 "refer to `<workspace>/src/LS_usb3_params.v`" | 同左 |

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

xHCI 标准部分（低 16 KiB，手册 §3.34.2.1–2.8 / §3.35.2.1–2.8 与 xHCI 1.1 一致）：

| 偏移 | 名称 | 手册复位值 | QEMU 模型值 | 说明 |
|------|------|-----------|-------------|------|
| `0x000` | `CAPLENGTH` | `HCIVERSION=0x110`, `CAPLENGTH=0x20` | `0x0100_0040` | 见偏差表 |
| `0x004` | `HCSPARAMS1` | USB2.0 核 `MAXPORTS=1`；USB3.0 核 `MAXPORTS=2`；均 `MAXINTRS=1`、`MAXSLOTS=0x40` | USB2.0 核 `0x0200_0140`；USB3.0 核 `0x0300_0140` | 端口数有意不同 |
| `0x008` | `HCSPARAMS2` | `ERSTMAX=0xf`, `IST=1` | `0x0000_000f` | 位序不同 |
| `0x00c` | `HCSPARAMS3` | `0` | `0` | |
| `0x010` | `HCCPARAMS1` | 见 p.4025 / p.4146 | `0x0008_7001` | 64 位地址 + 8 条 primary stream |
| `0x014` | `DBOFF` | 见 p.4026 / p.4147 | `0x2000` | doorbell 数组 |
| `0x018` | `RTSOFF` | 见 p.4026 / p.4147 | `0x1000` | runtime 寄存器 |
| `0x01c` | `HCCPARAMS2` | 见 p.4027 / p.4148 | — | 扩展能力 |
| `0x020`/`0x028` | Supported Protocol（USB 2.0） | — | `0x0200_0402` / `(u2<<8)\|1` | 端口 1…`u2_ports` |
| `0x030`/`0x038` | Supported Protocol（USB 3.0） | — | `0x0300_0002` / `(u3<<8)\|(u2+1)` | USB3.0 核 `u3=1`；USB2.0 核 `u3=0` |
| `0x040`+ | 运行寄存器 | — | `USBCMD`/`USBSTS`/`PAGESIZE`/`CRCR`/`DCBAAP`/`CONFIG` | 复位后 `USBCMD=0`、`USBSTS.HCH=1`、`PAGESIZE=1` |
| `0x440`+`0x10×(n−1)` | `PORTSC[n]` | — | 复位值 `0x200` | 只有 `PP=1`，`CCS=0`；HS 端口先排，SS 端口在后 |
| `0x1000`+ | runtime / interrupter | — | 1 个 interrupter | `numintrs=1` |
| `0x2000`+ | doorbell | — | 65 项 | `MAXSLOTS+1` |

Synopsys 全局块（`0xC100`–`0xD0xx`，手册 §3.34.2.9–2.143 / §3.35.2.9–2.112）：
`GSBUSCFG0/1`、`GTXTHRCFG`/`GRXTHRCFG`、`GCTL (0xC110)`、`GPMSTS`、`GSTS`、
`GUCTL1`、**`GSNPSID (0xC120)`**、`GGPIO`、`GUID`、`GUCTL`、`GHWPARAMS0-8`、
`GUSB2PHYCFG[0] (0xC200)`、`GUSB2I2CCTL`、`GUSB2PHYACC_ULPI`、
**`GUSB3PIPECTL[0] (0xC2C0)`（USB3.0 核）**、`GTXFIFOSIZ0-3`、`GRXFIFOSIZ0-2`、
`GEVNTADRLO/HI`、`GEVNTSIZ`、`GEVNTCOUNT`、device 模式的 `DCFG`/`DCTL`/
`DEVTEN`/`DSTS`/`DGCMD`/`DEPCMD[0..7]`/`DALEPENA`/`EPn_NEW_MAP0/1`，以及仅 USB3.0
核才有的 `GUSB2RHBCTL[0]`、`LU1LFPSRXTIM[0] (0xD000)`、`LINK_SETTINGS[0] (0xD020)`、
`LLUCTL[0] (0xD024)`、`LPTMDPDELAY[0] (0xD028)`。
**这一整块模型不实现**（见偏差表）。

### 实现方式（`hw/riscv/linkedsemi_c.c`）

控制器本体是 QEMU 现成的 xHCI 模型，机器侧只做实例化，端口数由表驱动：

```c
static const struct {
    int memmap_idx;
    int irq;
    int u2_ports;
    int u3_ports;
} linkedsemi_c_usbs[] = {
    { LINKEDSEMI_C_USB3_00, LINKEDSEMI_C_USB3_00_IRQ, 2, 1 },  /* 0x9400_0000 */
    { LINKEDSEMI_C_USB3_01, LINKEDSEMI_C_USB3_01_IRQ, 2, 1 },  /* 0x9410_0000 */
    { LINKEDSEMI_C_USB2_00, LINKEDSEMI_C_USB2_00_IRQ, 2, 0 },  /* 0x9420_0000 */
    { LINKEDSEMI_C_USB2_01, LINKEDSEMI_C_USB2_01_IRQ, 2, 0 },  /* 0x9428_0000 */
};

static void linkedsemi_c_usb_create(hwaddr base, hwaddr size, qemu_irq irq,
                                    int u2_ports, int u3_ports)
{
    DeviceState *usb = qdev_new(TYPE_XHCI_SYSBUS);   /* "sysbus-xhci" */

    qdev_prop_set_uint32(usb, "p2", u2_ports);   /* USB2 根端口数 */
    qdev_prop_set_uint32(usb, "p3", u3_ports);   /* SuperSpeed 根端口数 */
    qdev_prop_set_uint32(usb, "slots", 64);      /* 手册 MAXSLOTS = 0x40 */
    qdev_prop_set_uint32(usb, "intrs", 1);       /* 手册 MAXINTRS = 1 */
    ...
    create_unimplemented_device(fence_name, base + XHCI_LEN_REGS,
                                size - XHCI_LEN_REGS);
}
```

- 顶层窗口按手册给足（USB2.0 核 512 KiB、USB3.0 核 1 MiB），但模型只解码低
  16 KiB，其余用 `create_unimplemented_device()` 兜住（读 0、写忽略）；
- PLIC 上只有一条中断线（`MAXINTRS=1`），`sysbus_connect_irq()` 直接接；
- QEMU 的端口顺序是 **USB2 在前、SuperSpeed 在后**：USB3.0 核的端口 1/2 是 HS、
  端口 3 是 SS（`info mtree` 里能看到 `usb2 port #1/#2` + `usb3 port #1`）。

### 与手册的差异

| 项 | 手册 | 模型 | 原因 |
|----|------|------|------|
| `CAPLENGTH` | `0x20`（p.4023 / p.4144） | `0x40` | QEMU 的 `LEN_CAP` 固定 0x40，运行寄存器整体后移 0x20；Linux 用 `CAPLENGTH` 定位，因此无感 |
| `HCIVERSION` | `0x110`（xHCI 1.1） | `0x0100` | `hw/usb/hcd-xhci.c:2747` 硬编码；内核只在 `hci version 0x100` 这行日志里体现 |
| `MAXPORTS`（USB2.0 核） | 1（p.4023） | **2** | 见下文"坑 2"：QEMU 会为"最后一个空闲端口"自动串一个 USB 1.1 hub，单端口时所有设备只能跑 12 Mb/s |
| `MAXPORTS`（USB3.0 核） | 2 = 1×U2 + 1×SS（p.4144） | **3 = 2×U2 + 1×SS** | 同上；另外 SS 端口只接受 SuperSpeed 设备（`usb_check_attach()` 会拒绝更慢的设备），所以 HS 设备需要两个 U2 端口 |
| `MAXSLOTS` | `0x40` | `64` ✅ | 显式设置，否则默认值会被 `instance_init` 清成 1（坑 1） |
| `MAXINTRS` | 1 | 1 ✅ | 显式设置 |
| `HCSPARAMS2` | `ERSTMAX=0xf`, `IST=1` | `0x0000_000f`（`IST=0xf`, `ERSTMAX=0`） | QEMU 固定值；内核只按 `ERSTMAX` 分配事件环（0 → 1 段，够用） |
| DWC3 全局块 `0xC100`+ | 有（`GSBUSCFG0`…`U3RHBDBG`） | 未实现（读 0） | 见下文"客户机侧"：内核没有 dwc3 驱动，永远不会访问 |
| UTMI+ / PIPE3 PHY | 有 | 不建模 | QEMU 从不建模 USB PHY，xHCI 直接对接设备栈 |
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

**坑 2：端口数不能照抄手册。**
`hw/usb/bus.c:413` 在设备申请"总线最后一个空闲端口"时会自动创建一个 `usb-hub`
（`speedmask = LOW|FULL`，即 USB 1.1 hub）。单端口控制器因此永远把设备串在 hub 后面，
内核报 `not running at top speed; connect to a high speed hub`，实际速度掉到 12 Mb/s。
所以 USB2.0 核用 `p2 = 2`（手册 1），单个设备直连根端口跑 480 Mb/s；需要两块盘时用
`port=1`/`port=2` 显式指定即可（`-device usb-storage,drive=d,port=2`）。

USB3.0 核还要多一条：**SS 端口只接受 SuperSpeed 设备**——
`usb_check_attach()`（`hw/usb/bus.c:483`）在 `port->speedmask & dev->speedmask == 0`
时直接返回错误，`usb_device_realize` 会把设备创建整个失败掉（报
`Warning: speed mismatch trying to attach usb device ...`）。因此手册的
"1×U2 + 1×SS" 在模型里取成 `p2 = 2, p3 = 1`：一个 U2 端口给 HS 设备、一个备用，
SS 端口留给 SuperSpeed 设备。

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

- 用的是标准 **`generic-xhci`**（xhci-plat），**不是** `snps,dwc3`；四个核 QEMU 都用
  这个 compatible，与厂商节点写法一致（`reg` 取 64 KiB）；
- 出厂内核 `CONFIG_USB_DWC3` **未设置**（`CONFIG_USB_XHCI_HCD=y` +
  `CONFIG_USB_XHCI_PLATFORM=y` + `CONFIG_USB_DWC3 is not set`），所以 DWC3 全局块
  永远不会被访问——这也是模型不需要实现它的直接理由；
- **只有 usb300 有厂商 DTS 节点**；usb301 和两个 USB2.0-only 核的节点都是 QEMU 自己
  补的（`usb@94100000` / `usb@94200000` / `usb@94280000`）；
- xhci-plat 对带 SS 端口的控制器会注册**两个 root hub**（一条 USB2 总线 + 一条 USB3
  总线），所以 4 个核在 guest 里是 **6 条 USB 总线**：两个 `speed=5000` 的 SS root hub
  + 四个 HS root hub（实测）；
- QEMU 的 `usb-storage` 描述符里带 SuperSpeed 能力（`hw/usb/desc.c:502` 按描述符算
  `speedmask`），所以把它挂到 SS 端口时内核会按 **SuperSpeed** 枚举
  （`usb 6-1: new SuperSpeed USB device number 2`、`/sys/.../speed = 5000`），
  格式化/挂载/读写都正常——SS 数据通路可以验证，不需要 `usb-host`；
- 内核里可用性：`CONFIG_USB_STORAGE=y`、`CONFIG_USB_UAS=y`、`CONFIG_SCSI=y`、
  `CONFIG_BLK_DEV_SD=y`、`CONFIG_VFAT_FS=y`、`NLS_ISO8859_1=y`、
  `CONFIG_DEVTMPFS_MOUNT=y`（插上即出现 `/dev/sda`）；但
  `CONFIG_INPUT_EVDEV` 与 `CONFIG_HIDRAW` 未设置，`usb-kbd`/`usb-mouse` 无法
  作为验收点。

### 测试

**寄存器级 qtest**：`tests/qtest/linkedsemi-usb-test.c`，6 个用例，跑
`meson test -C build --suite qtest-riscv64`（当前 17 OK）。用例内部按
`usb_ctrls[]` 表遍历 4 个控制器（`{base, u2_ports, u3_ports, plic_irq, window}`）：

| 用例 | 断言 |
|------|------|
| `capability-registers` | 每个核都查 `CAPLENGTH`/`HCIVERSION`、`HCSPARAMS1`（USB2.0 核 `0x0200_0140`、USB3.0 核 `0x0300_0140`）、`HCSPARAMS2`、`HCCPARAMS1`、`DBOFF`/`RTSOFF`、**USB2 与 USB3 两条 Supported Protocol 的端口范围**、`CONFIG` |
| `capability-regs-read-only` | 向 cap 寄存器写 `0xffff_ffff` 后值不变 |
| `ports-reset-state` | 每个核的**全部端口**（USB3.0 核 3 个、USB2.0 核 2 个）`PORTSC` 只有 `PP=1`、`CCS=0` |
| `run-stop` | 复位后 `USBSTS.HCH=1`；置 `USBCMD.RS` 后 `HCH` 清零，清 `RS` 又置位；`PAGESIZE=1` |
| `window-fence` | `info mtree` 里**四个** fence 区域的名字与**精确地址范围**（USB3.0 核 `…94004000-…940fffff`，USB2.0 核 `…94204000-…9427ffff`），并验证窗口内读全 0 |
| `no-spurious-irq` | 没插设备时 PLIC 上 IRQ 64/65/66/67 的 pending 位全为 0 |

`HCSPARAMS1` 那一条同时锁住了 `MAXPORTS` / `MAXINTRS=1` / `MAXSLOTS=64`
（改回 `slots=1` 会立刻失败：`0x0200_0101 != 0x0200_0140`）。

**功能级 avocado**：`tests/avocado/machine_riscv_linkedsemi.py` 的 `LinkedsemiUsb`：

```
 (1/3) LinkedsemiUsb.test_usb_storage:       PASS
 (2/3) LinkedsemiUsb.test_usb3_superspeed:   PASS
 (3/3) LinkedsemiUsb.test_usb_hotplug:       PASS
```

- `test_usb_storage`：静态挂一块 16 MiB 镜像 → 断言 4 个控制器（`io mem 0x94…`）
  与 6 条 USB 总线 → `/dev/sda` 出现且 `usb-storage … USB Mass Storage device
  detected` → guest 内 `mkfs.vfat`/`mount`/写入/`umount`/重挂/读回 →
  **host 侧再打开镜像文件断言含写入的字符串**（证明数据真的穿过 xHCI DMA 落到后备文件）；
- `test_usb3_superspeed`：用 `bus=usb-bus.0`（第一个 USB3.0 核）把盘挂到 **SS 端口** →
  断言恰好 2 个 `speed=5000` 的 root hub、`USB3 root hub has no ports` 只出现 2 次
  （即只属于 USB2.0-only 核）→ 盘按 SuperSpeed 枚举 → FAT 往返 + host 侧镜像断言；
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
# HS 端口：插一块空盘，guest 里自己格式化
qemu-system-riscv64 -M linkedsemi_c -cpu c908v -smp 4 -m 4G \
    -bios fw_dynamic.bin -kernel Image -initrd busybox.cpio \
    -append 'root=/dev/ram rdinit=/init' -nographic \
    -device loader,file=zero_stage_boot.bin,addr=0x00c03f8000 \
    -drive if=none,file=usb.img,format=raw,id=stick \
    -device usb-storage,drive=stick

# SS 端口：挂到第一个 USB3.0 核的 SuperSpeed 端口
#   -device usb-storage,drive=stick,bus=usb-bus.0
# guest：
#   ls /sys/bus/usb/devices/*/speed          # 应能看到 5000
#   mkfs.vfat /dev/sda && mount /dev/sda /mnt && echo hi > /mnt/x && umount /mnt
```

调试脚本：`data-sheet/firm/probe-guest.py --qemu-arg=-drive --qemu-arg=…` 可以
自动登录 shell 并执行上面的命令。

### 数据来源与解析产物

- 手册：§1.2（p.17 特性）、§3.34（p.4023–4143 USB2.0）、§3.35（p.4144–4258
  USB3.0）、中断表（p.31–34）、地址映射（p.41）、per-instance glue 与时钟
  （§3.1.14，p.534–571）、`virtual_usb0/1`（§3.36，p.4259–4265）；
  USB3.0 关键页：`HCSPARAMS1`/`MAXPORTS=2` p.4144、`GHWPARAMS3` p.4186–4187
  （`SSPHY_INTERFACE=1`）、`GUSB3PIPECTL` p.4206、`LU1LFPSRXTIM`/`LINK_SETTINGS`/
  `LLUCTL`/`LPTMDPDELAY` p.4256–4258；
- 结构化数据：`.manual-cmu910/usb2-regs.json`、`usb2-fields.tsv`、
  `usb2-report.md`、`usb2-regs.yaml`（`scripts/manual/regparse.py --section 3.34
  --module usb2`；yaml 用 `--no-desc`）。解析得到 89 个寄存器 / 484 个字段，
  位域全覆盖校验 28/89——其余是手册把多个 `Res` 写成跨行/合并单元格，
  需要对位域逐个回原文核对；§3.35 的 112 个寄存器标题用同样的方法扫过
  （`3. 35. 2. N`），本次只需端口/PHY 参数，未单独跑 regparse；
- 固件侧证据（`data-sheet/firm/`，全部 gitignore）：`Image.config`
  （guest `/proc/config.gz` 逐字节还原）、`ls2010-common.dtsi`、
  `evb_ls2010-linux.dts`、`qemu-linkedsemi_c.dts`、启动日志。

### 实现状态

- 已接入（`linkedsemi_c_usbs[]` 表驱动，`{memmap_idx, irq, u2_ports, u3_ports}`）：

  | 核 | 窗口 | IRQ | `p2` / `p3` | 说明 |
  |----|------|-----|-------------|------|
  | usb300 | `0x9400_0000`（1 MiB） | 65 | 2 / 1 | USB3.0，含 1 个 SS 端口 |
  | usb301 | `0x9410_0000`（1 MiB） | 64 | 2 / 1 | USB3.0，含 1 个 SS 端口 |
  | usb200 | `0x9420_0000`（512 KiB） | 67 | 2 / 0 | USB2.0-only |
  | usb201 | `0x9428_0000`（512 KiB） | 66 | 2 / 0 | USB2.0-only |

- 已验证：4 个控制器 probe、6 条 USB 总线（其中 2 条 `speed=5000`）、
  `usb-storage` 在 HS 端口（480 Mb/s）与 **SS 端口（5000 Mb/s）**都能格式化/
  挂载/读写、双盘（`port=1`/`port=2`）、QMP 热插拔、寄存器级 6 个 qtest；
- 待做：

  | 项目 | 说明 |
  |------|------|
  | DWC3 全局块 | `0xC100`–`0xD0xx` 全部读 0；只在将来把内核切到 dwc3 驱动（`snps,dwc3`）时才需要（含 USB3 的 `GUSB3PIPECTL`/`LINK_SETTINGS` 等） |
  | `periph_sys_cfg` glue | `usb2xx_cfg_*`/`usb2xx_axi_ctrl`/`usb2xx_utmi_reg` 未建模（只有走厂商 glue 驱动才需要） |
  | §3.36 Virtual USB | `virtual_usb0/1`（`0x9601_2000`/`0x9601_3000`）未建模，服务于 PCIe vusb/vhub |
  | device（gadget）模式 | `DCFG`/`DEPCMD` 未实现 |
  | SuperSpeed Plus | 手册说支持 SS+（10 Gbps），QEMU 的 xHCI 只到 SuperSpeed；真正跑 SS+ 需要 `usb-host` 直通（本构建未开 `--enable-libusb`） |
  | `HCIVERSION` | 模型报 `0x0100`，手册为 `0x110`；要一致需给 xHCI 加属性（影响所有机器，暂不动） |

### 未决问题（open questions）

| # | 问题 | 现状 |
|---|------|------|
| 1 | "两个 USB2.0 + 两个 USB3.0"的依据 | 手册无明文实例表，p.9 框图只画 `USB0/USB1`；由 4 个地址窗口 + 4 条中断 + 4 套 per-instance 寄存器/时钟推断。需硬件/原理图确认 |
| 2 | 地址↔实例的对应关系 | 由厂商 DTS `xhci0@0x9400_0000` 的 `interrupts=<65>`（= `periph_usb300_intr`）推出 `usb0_s↔usb300`，其余按同规律类推（`usb1_s↔usb301`、`usb2p00_s↔usb200`、`usb2p01_s↔usb201`） |
| 3 | `GSNPSID (0xC120)` 复位值 | 手册该寄存器页面未取到复位值；模型不实现，故未影响 |
| 4 | `CAPLENGTH`/`HCIVERSION` 偏差是否要修 | 内核无感（用 `CAPLENGTH` 定位、只在日志里打印版本）；若要严格对齐需改公共 xHCI 模型 |
| 5 | §3.36 Virtual USB 的语义 | 7 页手册只给出"每个字段 `Read data from address 0x…, 0x8xx`"这种镜像/重定向描述，用途待确认（疑似 hypervisor 直通用） |

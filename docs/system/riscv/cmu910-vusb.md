## Virtual_USB 寄存器邮箱（`hw/usb/linkedsemi_vusb.c`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现（寄存器级）**。建模手册 §3.36 的全部 52 个寄存器、host 写记录
> FIFO 和一根中断线。**不含任何 xHCI 行为**：xHCI 语义由厂商软件引擎
> （`drivers/usb/gadget/udc/pcie_vusb/linkedsemi-pcie-vusb.c`）实现，真实 USB 流量
> 走片内 DWC_usb3（见 [USB 主机控制器文档](cmu910-usb.md)）。
>
> | 实例 | 窗口 | PLIC IRQ | FDT 节点 |
> |------|------|----------|----------|
> | virtual_usb0 | `0x9601_2000`（4 KiB） | 179 | **无** |
> | virtual_usb1 | `0x9601_3000`（4 KiB） | 178 | **无** |

### 这块 IP 不是 USB 控制器

它是一个 4 KiB 的**寄存器邮箱**，接在 PCIe host 和片内 CPU 之间：

```
外部 PCIe host ──读/写 0x000-0x1ff──┐
                                    ├──► 4 KiB 窗口 ──┬─► record FIFO ──► IRQ ──► CPU 软件引擎
片内 CPU 软件引擎 ──写 0x800+N──────┘                  └─◄─ regs[]（host 读到）◄──┘
```

四种访问的语义完全不对称，这是理解整个设备的关键：

| 访问 | 语义 | 数据去向 |
|------|------|----------|
| host 读 `N`（`0x000-0x1ff`） | 返回「CPU 写进 `0x800+N` 的值」 | `regs[N/4]` |
| host 写 `N`（`0x000-0x1ff`） | **变成一条记录进 FIFO**，不写寄存器 | record FIFO |
| CPU 写 `0x800+N` | 存进 `regs[N/4]`，供 host 读 | `regs[N/4]` |
| CPU 读 `0x208/0x20c` | 取记录：`0x208` 只看队首，`0x20c` 出队 | record FIFO |
| CPU 写 `0xc80+N` | vHub 端口块，存进 `regs[(0x480+N)/4]` | `regs[]` |
| host 读 `0x480+N` | 返回 CPU 写进 `0xc80+N` 的值（只读镜像） | `regs[]` |
| host 写 `0x480+N` | **丢弃**（host 没有写通路，见下节） | — |

host 侧只能访问到 `0x1ff`，所以 `recode_rdata1.paddr[9:1]` 里存的必然是 `0x200` 以下的
字节偏移，9 位永远够用；`0x200-0x20c`（厂商私有）和 `0x480-0x490`（端口块）只产生 CPU
侧写访问，**不会进记录 FIFO**。

所以 host 以为自己在操作标准 xHCI 寄存器，其实读到的是 BMC 侧软件算出来的影子值，
每次写都被记下来交给软件"重放"。

### 寄存器分组（UM §3.36）

| 组 | 偏移 | 个数 | 类型 | QEMU 行为 |
|----|------|------|------|-----------|
| Capability | `0x000-0x01c` | 8 | RW | 纯存储 |
| Operational | `0x080-0x0c4` | 13 | RW/RO | 纯存储（`0x08c` FRINDEX 例外，自计数） |
| Extended capability | `0x100-0x11c` | 6 | RW | 纯存储 |
| Doorbell | `0x130-0x14c` | 8 | **WO** | 读回 0；写进 FIFO |
| Runtime | `0x1a0`、`0x1c0-0x1dc` | 8 | RW/RO | 纯存储（`0x1a0` MFINDEX 自计数） |
| Port | `0x480-0x490` | 5 | RW | CPU 侧存储：只有写 `0xc80+N` 生效，host 读 `0x480+N` 可见、写被丢弃（见下节） |
| 厂商私有 | `0x200-0x20c` | 4 | 混合 | **唯一有真实行为的 4 个寄存器** |

厂商私有块：

| 偏移 | 名字 | 权限 | 说明 |
|------|------|------|------|
| `0x200` | `fifo_ctrl` | 混合 | 见下一节 |
| `0x204` | `clkdiv` | RW | 纯存储 |
| `0x208` | `recode_rdata1` | RO | 队首记录的 `{paddr[9:1], pwrite[0]}`，**只看不出队** |
| `0x20c` | `recode_rdata0` | RO | 队首记录的 `pwdata`，**读即出队** |

### vHub 端口块（`0x480-0x490`，UM §3.36.2.48-52）

手册对这 5 个寄存器只给了 `[31:0] RW 0x0` 和一句 `Read data from address 0xNNN, 0xcNNN`，
**没有子字段位图**，所以模型只做存储，不编造位语义。它们对应标准 xHCI 的端口寄存器组：

| 偏移 | 手册名 | 标准 xHCI 对应 | 标准语义（仅供参考，本模型不实现） |
|------|--------|----------------|-----------------------------------|
| `0x480` | `xhci_portsc` | PORTSC | `CCS`(0)、`PED`(1)、`PR`(4)、`PLS`(7:5)、`PP`(9)、`Speed`(13:10)、`LWS`(16)，以及一组 RW1C change 位 `CSC`(17)/`PEC`(18)/`PRC`(21)…，另有 `WPR`(31) |
| `0x484` | `xhci_portpmsc` | PORTPMSC | USB2：`L1S`/`RWE`/`HIRD`/`HLE`/`TestMode`；USB3：U1/U2 超时 |
| `0x488` | `xhci_portli` | PORTLI | USB3 专用（链路错误计数）；USB2 端口为 reserved |
| `0x48c` | `xhci_portlpmc` | PORTHLPMC | USB2 hardware LPM 参数（`HLE`/`HIRDM`…）；不支持 HLC 时 reserved |
| `0x490` | `xhci_doorbell` | （端口 doorbell） | 敲门让控制器去看该端口的环，见待确认表 |

**写入只有一个通道：`0xc80+N`。**

- CPU 写 `0xc80+N` → 存进 `regs[]`，host 读 `0x480+N` 得到该值；
- **host 写 `0x480+N` 被丢弃并记 `LOG_GUEST_ERROR`**（提示改用 `0xc80+N`）。依据：记录
  FIFO 的地址字段只有 `paddr[9:1]`（9 位，最大 `0x1FF`），**装不下 `0x480`**，所以主机侧
  根本没有写这块寄存器的通路；
- 两个窗口在模型里折叠到同一个 `regs[]` 字上（`reg = offset & 0x7ff`）。


### `fifo_ctrl`（`0x200`）

| 位 | 名字 | 类型 | 建模行为 |
|----|------|------|----------|
| 0 | `read_data_in_sel` | RW | 仅存储，**不建模**（驱动从不写） |
| 1 | `datain_intr_en` | RW | 与 `datain_intr_raw` 相与后驱动 IRQ |
| 2 | `datain_intr_clr` | W1C | **只在 FIFO 空时**才清 `datain_intr_raw` |
| 3 | `datain_intr_raw` | RO | 有记录待取（粘滞） |
| 4 | `overrun_err_intr_en` | RW | 与 overrun raw 相与后驱动 IRQ |
| 5 | `overrun_err_intr_clr` | W1C | 清 overrun raw |
| 6 | `overrun_err_intr_raw` | RO | FIFO 满时丢过数据（粘滞） |
| 7 | `s_time_count_en` | RW | **门控** FRINDEX/MFINDEX 的微帧计数器：清 0 后冻结 |
| 8 | `count_num_clr` | W1C | 清 FRINDEX/MFINDEX 的微帧计数器 |
| 14:9 | `ram_data_index` | RO | FIFO 当前条数 |
| 20:15 | `ram_intr_thres` | RW | 水位线：`0` 表示每条都中断，否则攒够 N 条 |

`datain_intr_clr` 的语义值得单独说明：驱动的 ISR 是「快照 `event_num` → 搬运 N 条 →
无条件写 `datain_intr_clr=1`」。如果 clr 无条件清 raw，那么**在 ISR 执行期间新到的
记录会丢掉中断**。同一条原则在反方向也成立：驱动只在
`enq_addr == deq_addr`（事件环已空）时才清 `USBSTS.EINT`。

### 时钟：FRINDEX（`0x08c`）与 MFINDEX（`0x1a0`）

两者是同一个**微帧计数器**（每 125 µs +1）的两个视图，都是 `[13:0]` 回绕：

- `MFINDEX` 是标准 xHCI 寄存器（runtime +0x00），host 驱动拿它做等时传输调度；
- `FRINDEX` 在标准 xHCI 里是保留位，这个名字来自 EHCI。

计数器受 `fifo_ctrl[7]`（`s_time_count_en`）门控：该位为 0 时**冻结在当前值**
（不再累加），置 1 后从冻结值继续计数；这样启停不会造成跳变。

### 待确认

| 项 | 现状 | 依据 |
|----|------|------|
| `read_data_in_sel`（`0x200[0]`）语义 | 按设计确认**不建模**，仅存储 | 驱动从未写过该位，FIFO 不需要把读出的数据再塞进去 |
| host 能否写端口块 `0x480-0x490` | 按**只读**建模：host 写丢弃，只能 CPU 经 `0xc80+N` 写 | 推论：记录地址字段只有 `paddr[8:0]`（≤`0x1FF`），装不下 `0x480`；需 RTL 确认是否另有通路 |

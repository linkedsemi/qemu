## SGPIO Monitor（`hw/gpio/linkedsemi_sgpio_monitor.c`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**（两个被动监听实例。
>
> | 项 | 值 |
> |----|----|
> | 窗口 | `SGPIO_monitor` = `0x4212_8000`–`0x4212_8FFF`、`SGPIO_monitor1` = `0x4212_C000`–`0x4212_CFFF`（各 4 KiB，APB `CPU0_SYS`） |
> | 中断 | `cpu_sgpio_monitor_intr` = **8**、`cpu_sgpio_monitor1_intr` = **174**（UM p.31 / p.35，c908 列） |
> | FDT 节点 | `/soc/sgpio-mon@42128000`、`/soc/sgpio-mon@4212c000`，`compatible = "linkedsemi,sgpio-mon"`；`aliases` `sgpio-mon0` / `sgpio-mon1`。**该 compatible 没有驱动/DTS 可对照**，属暂定 |
> | 规模 | 每实例 **32 drives × 3 bit = 96 bit / 方向**（3 个 32 位字），与 SFF-8485/8489 的帧长度一致 |
> | 观测对象 | monitor0 ← `SGPIO_MST0`，monitor1 ← `SGPIO_MST1`（机器创建时配对） |

### 手册信息（UM V0.6 §3.43）

手册只有一页半，没有框图/时序图/帧格式：

- "**Slave** Serial GPIO monitors SGPIO bus between Initiator and Target that follows **SFF-8485/8489**"（p.21）；
- 支持 **2 套**，每通道最多记录 **32 drives**（p.21）；
- 寄存器 8 个 / 字段 21 个，位域校验 8/8 通过（`.manual-cmu910/sgpio_mon-report.md`）。

外部规范（SFF-8485）补齐的部分：SGPIO 是 4 线总线（SClock / SLoad / SDataOut /
SDataIn），每个 drive 3 bit（Activity / Locate / Fault），SLoad 拉高后的**前 4 个 bit
位置是厂商自定义 pattern**。

### 与 SGPIO Master 的关系

```
   SGPIO Master（initiator）                 SGPIO Monitor（slave 侧旁听）
   ┌──────────────────────┐                ┌────────────────────────────┐
   │ SGPIOx 写 → out_data │──observe_data─►│ INITIATOR0..2（SDataOut）  │
   │ SGPIOx 读 ← in_data  │◄─observe_input─│ TARGET0..2（SDataIn）      │
   └──────────────────────┘                │ SLAVE_INTR.new_frame → IRQ │
                                           └────────────────────────────┘
```

- 同一台机器上 **master 主动、monitor 被动**，monitor 不参与 master 的寄存器读写，也没有回指指针（master 单向推送）；
- 观察窗口固定取 master 的 **group 0..2**（96 bit）；group 3..7 不在窗口内；
- `TARGET*` 镜像的是 master 的输入帧（`input0..input7` 注入的内容），也就是 target 方向。

### 三条必须记住的语义

1. **一帧 = master 的 group0/1/2 各写一次**，写完第 3 组时置 `NEW_FRAME` 并锁存。
2. **`SLOAD_PATTERN` 对的是帧的前 4 bit**（`INITIATOR0[3:0]`）：相等则 `VALID_FRAME=1`。
3. **`NEW_FRAME` 是 W1C**，写 1 清除；**`INTR_EN` 只控制 IRQ 线**，不影响状态位。

### 寄存器映射

| 偏移 | 名称 | 访问 | 复位 | 说明 |
|------|------|------|------|------|
| `0x000`–`0x008` | `INITIATOR0..2` | RO | 0 | Initiator（SDataOut）方向 96 bit 帧 |
| `0x00C`–`0x014` | `TARGET0..2` | RO | 0 | Target（SDataIn）方向 96 bit 帧 |
| `0x018` | `SLAVE_STATUS` | RW/RO | **`0x26`** | `sload_pattern[19:16]`、`data_upd[7]`、`order[6]`、`cap_dly[5]`(=1)、`en[4]`、`cpol[3]`、`cpha0[2]`(=1)、`cpha1[1]`(=1)、`valid_frame[0]` (RO) |
| `0x01C` | `SLAVE_INTR` | RW/W1C | 0 | `intr_en[16]`、`new_frame[0]` (W1C) |

`SLAVE_STATUS` 的 `[31:20]` 与 `[15:8]`、`SLAVE_INTR` 的 `[31:17]` 与 `[15:1]` 为保留，
读 0、写忽略（写入会在 `LOG_GUEST_ERROR` 里报出来）。

### 模型实现

- **不建模采样时序**：没有 SClock/SLoad 波形，`CAP_DLY`/`CPOL`/`CPHA0`/`CPHA1` 只存储
  （与 master 的 `clock_div` 同粒度）。
- **`DATA_UPD`**：1 = 每写一组就更新 `INITIATOR*/TARGET*`；0（复位值）= 帧末整体锁存。
- **`ORDER`**：1 = 帧末把新帧 **OR** 进旧值（不会漏掉两次轮询之间的瞬时状态）；
  0 = 覆盖。
- **`EN`**：0 时完全忽略总线（复位值 0，软件必须先打开）。
- **`VALID_FRAME`**：`frame_seen && ((INITIATOR0 & 0xF) == SLOAD_PATTERN)`；手册没写清
  "detected == set" 具体比什么，这里是按 SFF-8485 的 4 bit 帧头做的近似。
- **中断**：`new_frame` 置位不受 `intr_en` 影响，IRQ 线 = `new_frame && intr_en`；
  写 `INTR_EN` 后立即重算，所以"先挂起、后使能"能立刻出中断。

### 未建模

| 项 | 说明 |
|----|------|
| SClock/SLoad 时序 | 无波形，`CAP_DLY`/`CPOL`/`CPHA*` 不生效 |
| 真实 SLoad 上的 4 bit pattern | master 模型没有 SLoad 线，改用帧的前 4 bit 近似 |
| group 3..7 | 观察窗口只有前 96 bit，master 后 5 组的变化不会进 monitor |
| 目标侧独立注入 | `TARGET*` 只能通过 master 的 `inputN` 间接驱动，没有 monitor 自己的注入口 |

### 待确认

| # | 问题 | 当前处理 |
|---|------|----------|
| 1 | `INITIATOR*/TARGET*` 的 96 bit 到 3 个字的映射（线性 vs 按 bit-stream 分离） | 按"master group 0..2 线性镜像"实现；手册未定义 |
| 2 | `SLOAD_PATTERN` 比的是 SLoad 线上的 pattern 还是帧头 4 bit | 取帧头 4 bit（SFF-8485 语义近似） |
| 3 | `ORDER=1` 的"old + new"是 OR 还是别的合并 | 按 OR 实现 |
| 4 | FDT `compatible = "linkedsemi,sgpio-mon"` | 无驱动/DTS 可对照，属暂定 |
| 5 | CRG 里另有 `sgpio_slv` 的时钟（`cpu0_sys_cfg_reg4[17]`，p.158）和软复位（`0x140[6]`，p.146），但第三章没有对应章节 | 未建模，与 monitor 的关系无法从手册确认 |

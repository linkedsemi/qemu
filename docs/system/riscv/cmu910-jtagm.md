## JTAG Master 与 TAP 对端（`linkedsemi-jtagm` / `jtag-tap`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

CMU910PIX 集成 **2 套** JTAG Master 控制器（UM V0.6 §3.23，手册 p.25 也写
"Integrate 2 sets of JTAG Master"），每套的 TCK/TMS/TDI/TDO 引脚外接一条 JTAG
链。QEMU 侧每个 master 实例直接链接一个通用的 IEEE 1149.1 TAP 对端模型，
模拟链上目标器件的 IR/DR 移位与 IDCODE 返回。

| 实例 | 地址 | 窗口 | PLIC IRQ | 手册中断名 |
|------|------|------|----------|------------|
| `jtagm0` | `0x0130_C000` | 4 KiB | 132 | `cpu_jtagm0_intr`（e906 列 146） |
| `jtagm1` | `0x4210_4000` | 4 KiB | 131 | `cpu_jtagm1_intr`（e906 列 145） |

中断号取自 UM V0.5 System Interrupt 表的 **c908 intr No.** 列。寄存器块只在
窗口低 `0x34` 字节；其余地址读 0、写忽略。

FDT 节点 `/soc/jtagm@130c000` 与 `/soc/jtagm@42104000`：

- `compatible = "linkedsemi,ls-jtag-master", "linkedsemi,ls-jtag"`：
  第一项匹配 Linux 驱动 `drivers/jtag/linkedsemi-jtag.c`，第二项匹配 Zephyr
  `drivers/jtag/jtag_ls.c`；
- `reg`（4 KiB）、`interrupts = <IRQ 4>`；
- `clocks = <&fixed-clock-jtagm>`、`clock-names = "jtag-master-clk"`
  （Linux 驱动 `devm_clk_get(dev, "jtag-master-clk")`），固定频率 37.037 MHz。

### 1. 建模范围

**已建模**

- `SYSCTRL1..13` 寄存器块（`0x00`–`0x30`）；
- TMS / TDI / DW / TDO 四个 FIFO，各 **16 项**（手册未写深度，取自驱动注释
  "64 B / 16 entries"）；
- 硬件帧执行：向 `SYSCTRL12` 写 0 时，每个已入队的 `(TMS, TDI, DW)` 三元组
  在 TCK 上推进 `DW` 个周期，并把采样到的 TDO 按 LSB 优先拼成一个 32 位字
  压入 TDO FIFO；
- `raw / mask / status / clear` 中断通路和电平触发的 PLIC 中断线；
- TCK 分频、TXD/RXD 采样延时寄存器（只存储，不影响时序）；
- TRST 输出控制。

**未建模**

- TCK 真实时序：帧在 MMIO 写操作内立即完成，TCK 分频/采样延时不影响等待时间；
- 引脚复用（GPIO/pinctrl）：master 通过 QOM link 直接调用 TAP 对端；
- TRST 对 TCK 的门控：TRST 写 0 会立即复位对端 TAP，但模型在 TRST 保持低电平
  时仍响应 TCK/TMS。这是为了兼容不操作 TRST 的 4 线接法（Zephyr 驱动只配置
  TCK/TMS/TDI/TDO，从不写 `SYSCTRL11`）；
- TRST 引脚复位后的默认输出极性之外的物理电平、TCK 波形；
- 多器件级联 JTAG 链（模型只支持每个 master 连接一个 TAP 对端）。

### 2. 寄存器映射（UM V0.6 §3.23.2）

| 偏移 | 手册名 | 模型名 | 访问 | 复位 | 位域 / 说明 |
|------|--------|--------|------|------|-------------|
| `0x00` | `SYSCTRL1` | `intr_msk` | RW | 0 | `[4:0]` 中断使能，1 = 输出到 CPU |
| `0x04` | `SYSCTRL2` | `intr_clr` | WO | 0 | `[4:0]` 写 1 清对应状态；读 0 |
| `0x08` | `SYSCTRL3` | `intr_stt` | RO | 0 | `intr_stt = intr_raw & intr_msk` |
| `0x0C` | `SYSCTRL4` | `intr_raw` | RO | `0x0A` | 实时 FIFO 状态，见中断位表 |
| `0x10` | `SYSCTRL5` | `tms_fifo_wdata` | RW | 0 | TMS 帧写数据 `[31:0]` |
| `0x14` | `SYSCTRL6` | `tdi_fifo_wdata` | RW | 0 | TDI 帧写数据 `[31:0]` |
| `0x18` | `SYSCTRL7` | `dw_fifo_wdata` | RW | 0 | 每帧 TCK 周期数 `[5:0]` |
| `0x1C` | `SYSCTRL8` | `tdo_fifo_rdata` | RO | 0 | 读一次弹出 TDO FIFO 字 |
| `0x20` | `SYSCTRL9` | `fifo_push` | WO | 0 | `bit0=TMS`、`bit1=TDI`、`bit2=DW` 入队脉冲；仅 `FIFO_WREN=1` 时有效 |
| `0x24` | `SYSCTRL10` | `ctrl` | RW | `0x0101_0008` | `rxd_cap_dly[28:24]`(=1)、`txd_cap_dly[20:16]`(=1)、`tck_divider[11:0]`(=8) |
| `0x28` | `SYSCTRL11` | `trst_ctl` | RW | 0 | `bit0`：1 = TRST 高（释放），0 = TRST 低（复位） |
| `0x2C` | `SYSCTRL12` | `fifo_wren` | RW | 0 | `bit0`：1 = 允许软件写 FIFO；写 0 启动发送 |
| `0x30` | `SYSCTRL13` | `tdo_ft` | RW | 8 | TDO FIFO 快满阈值 `[3:0]`，`tdo_count > threshold` 置 `almost_full` |

中断位（`SYSCTRL1/2/3/4` 同位置）：

| 位 | 名称 | 置位条件（实时状态） |
|----|------|----------------------|
| 0 | `tx_fifo_full` | TMS/TDI/DW 任一 FIFO 满（16 项） |
| 1 | `tx_fifo_empty` | TMS/TDI/DW FIFO 全部为空 |
| 2 | `rx_fifo_full` | TDO FIFO 满（16 项） |
| 3 | `rx_fifo_empty` | TDO FIFO 为空 |
| 4 | `rx_fifo_almost_full` | TDO FIFO 项数 > `tdo_ft` |

`intr_raw` 复位值即 `bit1 | bit3 = 0x0A`（两个 FIFO 都空），与手册一致。

### 3. 行为说明

- **入队与启动**：`FIFO_WREN=1` 时写 `FIFO_PUSH` 把当前 TMS/TDI/DW 寄存器的值
  分别推入三个 FIFO（FIFO 满时丢弃并报 guest error）。写 `FIFO_WREN=0` 启动
  发送；模型在本次 MMIO 写内消费队首帧。`FIFO_WREN=0` 时 `FIFO_PUSH` 被忽略。
- **帧执行**：一帧由 TMS/TDI/DW 三个值组成。对 `i = 0 .. DW-1`，取 TMS/TDI
  的第 `i` 位（`i >= 32` 时为 0）驱动对端 TAP，并把返回的 TDO 位放到结果字的
  第 `i` 位。`DW` 为 6 位字段，支持到 32 位以上的 TMS/TDI（Zephyr 复位用
  `DW=9`、`TMS=0x1FF`）。
- **FIFO 背压**：TDO FIFO 满时停止消费后续 TX 帧，剩余帧留在 TX FIFO；软件读
  TDO 腾出空间后继续执行。
- **中断语义**：`intr_raw` 是 FIFO 状态的实时映射，不是锁存位；条件仍成立时
  写 `intr_clr` 不会把它清零（驱动通常在 ISR 中读走 TDO 或关 mask）。`intr_stt
  = intr_raw & intr_msk`，非 0 时拉高 PLIC 中断线。驱动典型用法：
  - Zephyr：`TDO_FT=0`，每帧产生一个 TDO 字就触发 `almost_full`；
  - Linux：一批 `n` 帧前设 `TDO_FT=n-1`，整批完成后 `tdo_count=n > n-1`
    触发一次中断，再连续读 `n` 个 TDO 字。
- **TRST**：写 `SYSCTRL11` 0 将 `trst_asserted=true` 传给对端 TAP，使其回到
  Test-Logic-Reset 并选 IDCODE；写 1 释放。复位后默认 0，对端 TAP 处于复位态。
- **读 TDO 空 FIFO**：返回 0，不报错。

### 4. TAP 对端模型（`jtag-tap`）

`hw/misc/jtag_tap.c` 实现 QOM 接口 `jtag-target`，并提供一个可配置的通用
IEEE 1149.1 TAP 目标。master 通过属性 `target`（`TYPE_JTAG_TARGET` 强引用
link）连接到它；每个 master 各有一个私有实例。

- 完整 16 状态 TAP 控制器，TMS 上升沿状态转移，`TRST`/TMS 复位回到
  Test-Logic-Reset；复位时 IR 选 `idcode-ir`。
- `Capture-IR` 装入 `ir-capture`（默认 `0x1`，符合低两位 `01` 的约定），
  `Update-IR` 锁存移位结果。
- DR 选择：
  - `IR == idcode-ir`（默认 `0x1`）：32 位 IDCODE 寄存器，`Capture-DR`
    装入 `idcode`；
  - `IR == user-ir`（默认 `0x2`）：宽度 `user-dr-width`（默认 32）的用户
    寄存器，`Capture-DR` 装入 `user-value`，`Update-DR` 把移位结果写回
    `user-value`（与真实 TAP 一样，**任何带 Update-DR 的扫描都会覆盖该寄存器**，
    即使 TDI 全 0）；
  - 其它情况（包括 BYPASS 全 1 和未知指令）：1 位 BYPASS 寄存器，捕获 0。
- 每周期按当前状态动作后再按 TMS 转移到下一状态：在 `Shift-DR/IR` 状态返回
  当前最低位并移入 TDI，因此在 TMS 路径结束后的第一批数据位移位即可得到
  Capture 装入的值。

QOM 属性（可用 `-global jtag-tap.<prop>=...` 覆盖所有对端实例）：

| 属性 | 类型 | 默认值 | 含义 |
|------|------|--------|------|
| `idcode` | uint32 | `0x4c534d01`（合成值，bit0=1） | IDCODE 寄存器值 |
| `ir-width` | uint32 | 4 | 指令寄存器位宽（1–32） |
| `ir-capture` | uint32 | `0x1` | Capture-IR 并行装入值 |
| `idcode-ir` | uint32 | `0x1` | 选择 IDCODE 的指令操作码，也是复位指令 |
| `user-ir` | uint32 | `0x2` | 选择用户数据寄存器的指令操作码 |
| `user-dr-width` | uint32 | 32 | 用户数据寄存器位宽（1–32） |
| `user-value` | uint32 | 0 | 用户数据寄存器初值；Update-DR 后保存新值 |

### 5. 机器集成

- `include/hw/riscv/linkedsemi_c.h`：增加 `LINKEDSEMI_C_JTAGM0/1` memmap 索引；
- `hw/riscv/linkedsemi_c.c`：增加中断号 132/131、memmap 项、FDT 节点与
  `/fixed-clock-jtagm`（37.037 MHz）；每个 master 创建一个 `jtag-tap` 对端并
  挂到 machine 的 QOM 树上，再通过 `target` link 连接；
- `hw/misc/Kconfig` / `hw/riscv/Kconfig`：`LINKEDSEMI_JTAGM` 由
  `RISCV_LINKEDSEMI_C` 选中，并 `select JTAG_TAP`；
- 没有对应的 Linux DTS 节点可对照，QEMU 生成的 FDT 同时列出 Linux 和 Zephyr
  的 compatible；Linux 驱动需要节点带 `jtag-master-clk` 时钟属性。

### 6. 测试

设备级 qtest：`tests/qtest/linkedsemi-jtagm-test.c`（11 个用例），以及
`linkedsemi-machine-test` 中对两个 FDT 节点和时钟的检查。

| 用例 | 覆盖点 |
|------|--------|
| `reset-values` | 两个实例的寄存器复位值、RAW 复位值 `0x0A`、IRQ 线为低 |
| `register-masks` | 保留位读 0、RO 忽略写、WO 读 0、MSK/CTRL/TRST/DW/FT 写掩码 |
| `fifo-push-gate-and-depth` | `FIFO_WREN=0` 时 push 被忽略、16 项 FIFO 满/空状态、TDO 满 |
| `fifo-backpressure` | TDO 满时暂停消费 TX 帧，读 TDO 后恢复 |
| `irq-threshold-and-masking` | Zephyr 风格 `TDO_FT=0` 单帧触发、mask/clear、读 TDO 消中断 |
| `irq-linux-batch-threshold` | Linux 风格 4 帧 + `TDO_FT=3` 批次中断 |
| `tap-idcode-scan` | 默认/`-global` IDCODE、IR 扫描、`user-value` 属性 |
| `tap-ir-bypass-and-user-dr` | IR capture、BYPASS 1 位移位、未知 IR、用户 DR 读写、TMS/TRST 复位 |
| `multiframe-batch` | 一次启动 2 帧 × 16 bit，连续移位并拆分 TDO 字 |
| `zephyr-byte-frames` | Zephyr 驱动 4 帧 × 8 bit 字节扫描 IDCODE |
| `two-instances-and-irq-lines` | 两个实例 FIFO/中断线独立、各自私有 TAP 对端 |

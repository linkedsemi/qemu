## WDT 看门狗（`linkedsemi_wdt`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**（`hw/watchdog/linkedsemi_wdt.c`）。当前接入 **WDT0**
> （`0x0130_1000` / PLIC **2**，cpu0_sys 自己的看门狗）和 **WDT7**
> （`0x6050_F000` / PLIC **111**，监视 C908 核的看门狗），FDT 节点
> `watchdog@1301000` / `watchdog@6050f000`（`compatible = "linkedsemi,ls-wdt"`）；
> 其余 6 个实例按需再挂（表驱动，加一行即可）。
> 复位/中断行为按 §3.29 实现为"第一次下溢置中断、第二次下溢（未喂狗 / 未清中断）
> 触发 `watchdog_perform_action()`"，可用 `-watchdog-action` 控制。

### 手册特性（UM §1.3.28、§3.29）

- SoC 共 **8 个 WDT** 实例（WDT0–WDT7），同一 IP；
- 独立看门狗（IWDG）：由自己的独立低速时钟供钟，主时钟失效时仍可工作，
  也用于从 deep sleep 中被看门狗中断唤醒；
- 递减到 0 时产生**中断或复位**（可编程）：整芯片复位 / CPU 中断 / 外部复位信号；
- **两段式**：第一次下溢 → 中断；若中断仍未被清、再次下溢 → 复位系统（`wdt_rst_en`）；
- 各功能模块的复位范围可配置（"Configurable reset selection control"）。

### 实例、复位信号与中断（UM p.31–34、p.38–43、p.175–180）

8 个实例是**同一 IP 的 8 个独立"看门狗源"**，各自的复位输出信号与监视对象如下：

| 实例 | 基址（总线窗口） | 复位输出信号 | 监视 / 复位对象 | 中断名 | C908 中断号 | e906 中断号 |
|------|------------------|--------------|-----------------|--------|-------------|-------------|
| WDT0 | `0x0130_1000`（APB CPU0_SYS） | `wdt0_cpu0_sys_rst_n` | cpu0_sys 域 | `cpu_wdt0_intr` | **2** | 16 |
| WDT1 | `0x6050_1000`（APB CPU1_SYS） | `wdt1_cpu1_sys_rst_n` | cpu1_sys 域 | `cpu_wdt1_intr` | 106 | 120 |
| WDT2 | `0xA402_1000`（APB DDR_SYS） | `wdt2_ddr_sys_rst_n` | ddr_sys | `ddr_wdt2_intr` | 107 | 121 |
| WDT3 | `0x9092_9000`（APB PIPE_SYS） | `wdt3_pipe_sys_rst_n` | pipe_sys（PCIe/eMMC/SGMII） | `pipe_wdt3_intr` | 108 | 122 |
| WDT4 | `0x9600_1000`（APB PERIPH_SYS） | `wdt4_periph_sys_rst_n` | periph_sys（UART/I2C/ETH/USB） | `periph_wdt4_intr` | **63** | 77 |
| WDT5 | `0xA001_3000`（AXI TOP_SYS / ana） | `wdt5_ana_sys_rst_n` | ana_sys（模拟 / 顶层） | `ana_wdt5_intr` | 109 | 123 |
| WDT6 | `0x4210_8000`（APB CPU0_SYS 扩展） | **`wdt6_e906_rst_n`** | **e906 核**（"for monitoring the e906 core"） | `cpu_wdt6_intr` | 110 | 124 |
| WDT7 | `0x6050_F000`（APB CPU1_SYS） | **`wdt7_c908_rst_n`** | **C908 核**（"for monitoring the C908 core"） | `cpu_wdt7_intr` | **111** | 125 |

> 手册中断表有两列：`c908 intr No.` 与 `e906 intr No.`。`linkedsemi_c` 的 CPU 是
> **C908**，所以设备树 / PLIC 里必须用**第一列**（第二列是片上 e906 安全核的编号，
> 例如 WDT0 的 16 属于 e906，不是本机型使用的号）。

### 复位目标选择（§3.1.11.129–137，p.175–180，位于 CPU0_SYS_CFG）

每个 WDT 的超时复位能作用于哪个域是可编程的：下面每个寄存器的 **bit0–7 对应
wdt0–7**（bit8 是外部 `pad_ex_rst_n` 输入），置 1 表示该 WDT 的复位信号允许复位
该目标。

| 偏移 | 寄存器 | 作用目标 |
|------|--------|----------|
| `0x200` | `ctrl_ex_i_rstn_en` | **整个芯片**（bit8 = pad 复位输入） |
| `0x204` | `ctrl_wdt_cpu0_sys_i_rstn_en` | cpu0_sys |
| `0x208` | `ctrl_wdt_cpu1_sys_i_rstn_en` | cpu1_sys |
| `0x20c` | `ctrl_wdt_ddr_sys_i_rstn_en` | ddr_sys |
| `0x210` | `ctrl_wdt_pipe_sys_i_rstn_en` | pipe_sys |
| `0x214` | `ctrl_wdt_periph_sys_i_rstn_en` | periph_sys |
| `0x218` | `ctrl_wdt_ana_sys_i_rstn_en` | ana_sys |
| `0x21c` | `ctrl_wdt_e906_i_rstn_en` | **e906**（bit6 = wdt6） |
| `0x220` | `ctrl_wdt_c908_i_rstn_en` | **c908**（bit7 = wdt7） |

此外每个 WDT 都有独立的**外部复位引脚** `pad_wdt0..7_rst_n_o`（p.1128 的调试/strap
寄存器里列出这 8 个输出），对应特性里的"External signal: to externally reset
controller"。

> 当前模型**没有**实现这套复位目标选择：超时直接走 `watchdog_perform_action()`
> （等价于"复位整机"）。见下文"实现状态"里的待办。

### 寄存器映射（§3.29.2，p.3920–3921）

| 偏移 | 名称 | 访问 | 复位值 | 位域 |
|------|------|------|--------|------|
| `0x000` | `wdt_load` | RW | `0x0000_0000` | `wdt_load[31:0]`：计数器装载值 |
| `0x004` | `wdt_ctrl` | RW | `0x0000_0004` | `wdt_cnt_clr[3]`（**W1T**）、`wdt_intr_clr[2]`（**复位 1**）、`wdt_rst_en[1]`、`wdt_en[0]` |
| `0x008` | `wdt_cnt` | RO | `0xFFFF_FFFF` | `wdt_cnt[31:0]`：当前计数值 |
| `0x00C` | `wdt_intr` | RO | `0x0000_0000` | `wdt_intr[0]`：中断状态 |

位语义（手册原文要点）：

- **`wdt_en`**：低 = 计数器停止；**上升沿**把计数器置为 `wdt_load`。
- **`wdt_load`**：计数器启动时、以及计数**到 0 时**装载的值（自动重装）。
- **`wdt_load = 0`（复位值）**：硬件上计数到 0 后每个计数时钟都会下溢。模型按
  `MAX(wdt_load, 1)` 个 tick 作为周期，因此 `wdt_load = 0` 不再是特殊分支：使能后每个 tick
  下溢一次（不会排程零延迟定时器）。运行中改写 `wdt_load` 不影响当前周期，在下一次
  装载（使能上升沿 / 喂狗 / 下溢）时生效。
- **`wdt_cnt_clr`**（W1T）：写 1 清计数器（喂狗）。
- **`wdt_intr_clr`**：高有效**电平**——为 1 期间中断被清除；**复位值为 1**，
  所以上电后看门狗中断默认是"被屏蔽"的，软件必须先写 0 才允许中断挂起。
- **`wdt_rst_en`**：为 1 时，若计数到 0 且中断未被清除，**第二次**到 0 就复位系统。
- **`wdt_cnt`** 复位读数为 `0xFFFF_FFFF`（未使能状态）。

### 状态机（两段式看门狗）

模型用**单相状态**描述整个看门狗：`s->reg[]` 之外没有任何布尔标志，只有一个
`LinkedSemiWDTPhase`（`DISABLED` / `RUNNING` / `FIRST_TIMEOUT` / `RESET_TRIGGERED`）。
下面这张图与 `hw/watchdog/linkedsemi_wdt.c` 一一对应，每个转换对应一个同名函数。

```mermaid
stateDiagram-v2
    direction TB

    [*] --> DISABLED : SYS_RST

    DISABLED: DISABLED 禁用态, timer 停止, wdt_cnt 保持冻结值
    RUNNING: RUNNING 运行态, 正常倒计时, 没有未处理的下溢
    FIRST_TIMEOUT: FIRST_TIMEOUT 一阶段, 已置中断并重装, 继续倒计时
    RESET_TRIGGERED: RESET_TRIGGERED 二阶段, 已请求 watchdog action, 停表且 wdt_cnt 冻结为 0

    DISABLED --> RUNNING : START
    DISABLED --> DISABLED : FEED
    RUNNING --> RUNNING : FEED
    RUNNING --> FIRST_TIMEOUT : TO_1ST
    RUNNING --> DISABLED : STOP
    FIRST_TIMEOUT --> FIRST_TIMEOUT : TO_2ND_IGN
    FIRST_TIMEOUT --> RESET_TRIGGERED : TO_2ND_RST
    FIRST_TIMEOUT --> RUNNING : FEED / CLR_INTR
    FIRST_TIMEOUT --> DISABLED : STOP
    RESET_TRIGGERED --> DISABLED : STOP / SYS_RST
```

转换事件与条件：

| 事件 | 触发条件 | 状态迁移 | 模型实现 |
|------|----------|----------|----------|
| `SYS_RST` | 设备复位 | → `DISABLED` | `linkedsemi_wdt_reset()`：`wdt_load = 0`、`wdt_intr_clr = 1`、`wdt_cnt = 0xFFFF_FFFF` |
| `START` | 写 `wdt_ctrl`，`wdt_en` 0→1 | `DISABLED` → `RUNNING` | `linkedsemi_wdt_start()`：装载 `wdt_load`，按 `MAX(wdt_load, 1)` 个 tick 排程 |
| `STOP` | 写 `wdt_ctrl`，`wdt_en` 1→0 | 任意 → `DISABLED` | `linkedsemi_wdt_stop()`：把剩余计数冻结进 `wdt_cnt`，停表 |
| `FEED` | 写 `wdt_ctrl.wdt_cnt_clr = 1`（W1T） | `RUNNING` / `FIRST_TIMEOUT` → `RUNNING`；`DISABLED` 自环 | `linkedsemi_wdt_feed()`：重装并重新排程；`DISABLED` 下只把 `wdt_cnt` 读数设为 `wdt_load` |
| `CLR_INTR` | 写 `wdt_ctrl.wdt_intr_clr = 1` | `FIRST_TIMEOUT` → `RUNNING` | `linkedsemi_wdt_clear_intr()`：清 `wdt_intr[0]`、撤中断线，计数从当前位置继续 |
| `TO_1ST` | 下溢，且此前没有未处理的下溢 | `RUNNING` → `FIRST_TIMEOUT` | `linkedsemi_wdt_first_timeout()`：置 `wdt_intr[0]` 并拉 PLIC（`wdt_intr_clr = 1` 时只屏蔽中断），重装续跑 |
| `TO_2ND_RST` | 下溢、已有未处理下溢、且 `wdt_rst_en = 1` | `FIRST_TIMEOUT` → `RESET_TRIGGERED` | `linkedsemi_wdt_second_timeout()`：`watchdog_perform_action()`、停表、`wdt_cnt` 冻结为 0 |
| `TO_2ND_IGN` | 下溢、已有未处理下溢、且 `wdt_rst_en = 0` | `FIRST_TIMEOUT` 自环 | 同上：只重装续跑，等待 `wdt_rst_en` 打开后的下一次下溢 |

几点约定：

- **`RESET_TRIGGERED` 有两个出口**：`SYS_RST`（`-watchdog-action reset` 时 QEMU 复位整机，
  之后设备回到 `DISABLED`）和 `STOP`（写 `wdt_en = 0`）。后者是给
  `-watchdog-action none / pause / debug` 准备的：此时 guest 仍在运行，但看门狗已停表，
  只有先关掉再打开 `wdt_en` 才能重新武装。
- **`TO_2ND_RST` 只看 `wdt_rst_en`**，不看 `wdt_intr_clr`：后者是电平式的中断屏蔽 /
  清除位，只在 `TO_1ST` 决定是否置中断时用到。（手册措辞是"中断未被清除"；当
  `wdt_intr_clr = 1` 屏蔽中断时是否仍算"未清除"，待硬件确认。）
- **运行中改写 `wdt_load` 不影响当前周期**：只有 `START` / `FEED` / 下溢重装时才重新读取。
- 上电后 `wdt_intr_clr` 复位为 1（中断被屏蔽），所以 `TO_1ST` 不会置位 `wdt_intr[0]`，
  但状态照样进入 `FIRST_TIMEOUT`，`wdt_rst_en = 1` 时第二次下溢依然会触发动作。

### 与时钟 / 调试的耦合（均属未建模的 CRG）

各实例的 APB 时钟门控与 LRC 计数时钟选源分布在不同 CRG 块里（复位值均为 0 = 门控关）：

| 实例 | 计数时钟（LRC 选源 + 门控） | APB 时钟门控 |
|------|------------------------------|--------------|
| WDT0 | `cpu0_sys_cfg 0x000`（选源：`0x1` `clk_cpll_32k` / `0x2` `clk_bpll_50m`）、`0x004`（门控 bit0） | `cpu0_sys_cfg` 的 `wdt0_apb_clk` 门控位 |
| WDT6 | `cpu0_sys_cfg 0x0a8`、`0x0ac` | `cpu0_sys_cfg` 的 `wdt6_apb_clk` 门控位 |
| WDT1 / WDT7 | `cpu1_sys_cfg` 对应选源/门控寄存器 | `cpu1_sys_cfg` 的 `wdt1_apb_clk` / `wdt7_apb_clk` 门控位 |
| WDT2 | 未单独列出（随 ddr_sys 的 APB 时钟） | `cpu1_sys_cfg 0x278 ddr_sys_cfg_reg1` → `wdt2_apb_clk_clk_cg0_3` |
| WDT3 | 同上 | `cpu1_sys_cfg 0x284 pipe_sys_cfg_reg2` → `wdt3_apb_clk_clk_cg0_4` |
| WDT4 | 同上 | `cpu1_sys_cfg 0x290 periph_sys_cfg_reg2` → `wdt4_apb_clk_clk_cg0_1` |
| WDT5 | 同上 | `cpu1_sys_cfg 0x2a4 top_sys_cfg_reg3` → `wdt5_apb_clk_clk_cg0_4` |

另外：

| 项目 | 位置（手册） | 说明 |
|------|--------------|------|
| 调试暂停 | `cpuc908_soft_wdt_dbg`（p.241）/ `cpue906_soft_wdt_dbg`（p.171） | 调试模式下门控 WDT 时钟、计数器暂停 |
| WDT7 复位门控 | `cpu1_sys_cfg wdt7_rst_n_en (0x3a0)` | `1'b1`：允许 `cpuc908_i_rst_n` 复位 WDT7 |
| 复位范围 | `cpu0_sys_cfg 0x200–0x220` | 见上文"复位目标选择" |

> 手册里 p.171（CPU0_SYS_CFG 章）的位叫 `cpue906_soft_wdt_dbg`、p.241（CPU1_SYS_CFG
> 章）叫 `cpuc908_soft_wdt_dbg`，命名与所属章节相反，疑似手册笔误——实现时按
> "本核 CRG 控制本核 WDT 调试暂停"理解。

### 测试

```bash
# linux系统测试
qemu-system-riscv64 -M linkedsemi_c -cpu c908v -smp 4 -m 4G \
    -bios fw_dynamic.bin -kernel Image -initrd busybox.cpio \
    -append "root=/dev/ram rdinit=/init" \
    -device loader,file=zero_stage_boot.bin,addr=0x00c03f8000 \
    -nographic \
    -msg timestamp=on \
    -trace 'enable=linkedsemi_wdt_*' -trace file=/tmp/wdt.trace

# 复位值
devmem 0x1301000   # wdt_load   → 0x00000000
devmem 0x1301004   # wdt_ctrl   → 0x00000004   (intr_clr 复位为 1)
devmem 0x1301008   # wdt_cnt    → 0xFFFFFFFF
devmem 0x130100c   # wdt_intr   → 0x00000000

# load 16 秒（32768*16 tick）并使能：en=1, rst_en=0, 中断不屏蔽
devmem 0x1301000 32 0x80000
devmem 0x1301004 32 0x1
devmem 0x1301008                 # 剩余计数，可见递减
devmem 0x130100c                 # → 0x00000000(未超时)
sleep 16
devmem 0x130100c                 # → 0x00000001(已超时)
devmem 0x4000001000              # PLIC pending word0 → 0x00000004（IRQ 2 = bit2）

# 喂狗（cnt_clr，W1T 写 1 触发、读回 0）
devmem 0x1301004 32 0x9
devmem 0x1301008                 # 回到 ~0x8000

# 停表（计数冻结）
devmem 0x1301004 32 0x0
devmem 0x1301008                 # 之后不再变化

# 2s后重启
devmem 0x1301000 32 0x8000    # wdt_load = 1 s
devmem 0x1301004 32 0x3       # en=1 | rst_en=1（中断不屏蔽）
```

### 数据来源与解析产物

- 手册：§1.3.28（p.22 特性）、§3.29（p.3920–3921 寄存器）、中断表（p.31–34）、
  地址映射（p.38–43）、复位目标选择 `ctrl_wdt_*_i_rstn_en`（§3.1.11.129–137，
  p.175–180）、`pad_wdt0..7_rst_n_o`（p.1128）、CRG 时钟/复位（§3.1.11.1–2/43–44、
  §3.1.12.159–170/233）；
- 结构化数据：`.manual-cmu910/wdt-regs.json`、`wdt-fields.tsv`、`wdt-report.md`
  （由 `scripts/manual/regparse.py --section 3.29` 生成）。
  注意 `wdt_cnt` 的复位值在 PDF 里被换行拆成 `0xfffff` + `fff`，解析器认出了寄存器
  但没有识别该字段，实现时以 `0xFFFF_FFFF` 为准。

### 实现状态

- 模型：`hw/watchdog/linkedsemi_wdt.c`（4 个寄存器 + `QEMUTimer` 递减计数器）；
  两段式行为由四状态机 `LinkedSemiWDTPhase` 描述（见上文「状态机」）：下溢时自动重装
  `wdt_load`，第一次置 `wdt_intr[0]` 并拉 PLIC，第二次（未喂狗 / 未清中断）调用
  `watchdog_perform_action()`（遵守 `-watchdog-action`）后停表；
- 已接入（`hw/riscv/linkedsemi_c.c` 里的 `linkedsemi_c_wdts[]` 表驱动）：
  **WDT0** `0x0130_1000` / PLIC **2**、**WDT7** `0x6050_F000` / PLIC **111**；
  FDT 节点 `watchdog@1301000`、`watchdog@6050f000`，`compatible = "linkedsemi,ls-wdt"`；
- 实测（真 guest，`devmem`）：复位值 `load=0 / ctrl=0x4 / cnt=0xFFFF_FFFF / intr=0`；
  `wdt_en` 上升沿装载并递减；1 秒后 `wdt_intr[0]=1` 且 PLIC pending 对应位置 1
  （WDT0 → word0 bit2 = `0x4`，WDT7 → word3 bit15 = `0x8000`）；`intr_clr` 清中断；
  `cnt_clr` 喂狗重装；`wdt_en=0` 冻结计数；
- 设备创建：模型导出 `linkedsemi_wdt_create(addr, irq)`（与 `linkedsemi_rtc_create`
  同风格），机器侧用 `linkedsemi_c_wdts[]` 表 + 循环调用，新增实例只需加一行；
- **追踪（trace）**：`hw/watchdog/trace-events` 注册了 `linkedsemi_wdt_read` /
  `linkedsemi_wdt_write`（只加了这两个），用 `-trace 'enable=linkedsemi_wdt_*'`
  打开，例如：

  ```
  linkedsemi_wdt_write offset 0x000 value 0x00000100   # wdt_load = 0x100
  linkedsemi_wdt_write offset 0x004 value 0x00000001   # wdt_en = 1
  linkedsemi_wdt_read  offset 0x008 value 0x00000072   # 剩余计数
  linkedsemi_wdt_read  offset 0x00c value 0x00000001   # 已超时
  ```

- **寄存器级 qtest**：`tests/qtest/linkedsemi-wdt-test.c`，10 个用例
  `reset-values` / `enable-loads-counter` / `timeout-irq` / `feed-reloads` /
  `stop-freezes` / `zero-load-min-period` / `load-cleared-while-running` /
  `second-timeout-resets`（用 `-watchdog-action reset` 验证第二次下溢真的复位系统）/
  `clear-intr-cancels-reset`（`TO_1ST` 后清中断则不复位）/ `no-rst-en-keeps-running`；
  运行 `meson test -C build --suite qtest-riscv64`；
- 时钟基准：`clk_freq` 固定为 `LINKEDSEMI_WDT_CLK_HZ`（32768，来源见上文，
  **待硬件确认**），尚未做成 QOM 属性；
- 待做：
  | 项目 | 说明 |
  |------|------|
  | **复位目标选择** | 未实现 `cpu0_sys_cfg 0x200–0x220`（整机 / 各 sys / e906 / c908）与 `pad_wdtN_rst_n_o`；目前超时一律走 `watchdog_perform_action()`（等价整机复位） |
  | 其余 6 个实例 | WDT1–WDT6 未接入（含监视 e906 的 WDT6）；表里加一行即可 |
  | `clk-freq` 属性化 | 现在常量写死 32768，无法切到 `clk_bpll_50m` 档 |
  | `wdt_cnt` 精度 | 读值由定时器到期时间反算（`timer_expire_time_ns()`），未与真实分频对齐验证 |
  | 驱动 / DTS | 内核暂无 WDT 驱动、厂商 DTS 无 wdt 节点 |

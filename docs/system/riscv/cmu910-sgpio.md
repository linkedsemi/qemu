## SGPIO Master（`hw/gpio/linkedsemi_sgpio.c`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**（两个 Master 实例）。
>
> | 项 | 值 |
> |----|----|
> | 窗口 | `SGPIO_MST0` = `0x4200_C000`–`0x4200_CFFF`、`SGPIO_MST1` = `0x4200_D000`–`0x4200_DFFF`（各 4 KiB，APB `CPU0_SYS`） |
> | 中断 | `cpu_sgpio_mst0_intr` = **7**、`cpu_sgpio_mst1_intr` = **6** |
> | FDT 节点 | `/soc/sgpio@4200c000`、`/soc/sgpio@4200d000`，`compatible = "linkedsemi,sgpiom"`；`aliases` `sgpio0` / `sgpio1` |
> | 规模 | **每个实例** 8 组 × 32 路 = **256 输入 + 256 输出**；两个实例**同构**，各自都是双向的（合计 512 进 / 512 出），不存在"一个管输入、一个管输出"的分工 |

### 手册信息（UM V0.6 §3.42）

寄存器 **73 个 / 294 个字段**

UM p.20「Master Serial GPIO Controller」特性列表（本文件的语义依据）：

- Directly connected to APB bus
- **Co-work with external serial-chained TTL components (74LV165/74LV595)**
- Support 2 Sets SGPIO Master，每套 **256 input and output**
- Shift clock is from **APB bus clock** divided by a programmable value
- **All of the 4 control pins (In/Out/Clock/Load) are multiplexed with GPIO pins**
- Programmable shift-load clock length
- Support interrupt option for each **input** port
- Interrupt sensitivity：Level-High / Level-Low / Edge-High / Edge-Low
- Support reset tolerance option for each **output** port
- Support input signal masking option the registers will maintain the
  signal state that existed prior to the masking taking effect
- Support push-pull and open-drain options

#### 输入信号从哪里来

`Master` 本身不产生输入，它是**外部串链的采样端**：

```
外部被监控信号 ──► 74LV165 (并行入/串行出, 每片 8 路) ──串链──► SGPIO `In`
                                                                    │ 移位
SGPIOx 寄存器（读）◄─────────────────────────────────────────────────┘

SGPIOx 寄存器（写）──► `Out` ──串链──► 74LV595 (串行入/并行出) ──► 外部负载
                          Clock / Load 由 SGPIO 产生（APB ÷ clock_div）
```

- **输入来源** = 74LV165 链的输出（QH'）；**输出负载** = 74LV595 链。
- 上面的 In/Out 两条链是**每个实例各一套**：MST0 与 MST1 结构完全相同，只有基址
  （`0x4200_C000` / `0x4200_D000`）和 IRQ（7 / 6）不同，两者都是双向的。
- 一个帧位置 = 一对（1 位输入 + 1 位输出），所以驱动把 256 路编成 **512 个
  gpio 号**（偶号输入、奇号输出）。
- 引脚最终落在哪组 pad 由 GPIO 控制器决定：§3.24.2.171 `multiplex_sel`
  (0x2c8) `[30] sgpio_master_multiplex_sel`（1 → `sgpio_master11*`，
  0 → `sgpio_master10*`，复位 0）。
- 板上具体用几片 165/595、接哪些 pad，**手册与驱动都不约束**，属板级设计。

### 三条必须记住的语义

1. **`SGPIOx` 是读写别名寄存器**（§3.42.2.1, p.4875 原文 "Write Port data out
   register, Read Port data in"）：写进去的是输出帧，读出来的是输入帧。
2. **`READ_DATA` 是输出回读**。
3. **`STATUS` 是 W1C**，写 1 清、写 0 保持。

### 中断

- 一个实例只有**一根**中断线：8 个 `STATUS & INTR_EN` 的 OR。
- 触发码由 `TYPE2/TYPE1/TYPE0` **同一 bit 位置的三个位**拼成（§3.42.2.3-2.5）：

| type2 | type1 | type0 | 触发 |
|-------|-------|-------|------|
| 0 | 0 | 0 | 下降沿 |
| 0 | 0 | 1 | 上升沿 |
| 0 | 1 | 0 | 低电平 |
| 0 | 1 | 1 | 高电平 |
| 1 | x | x | 双沿 |

- 电平模式在**输入帧变化时**按当前电平判定，因此保持电平只产生一次中断，
  不会变成中断风暴。

### 模型实现（`hw/gpio/linkedsemi_sgpio.c`）

- **不建模移位时序**：没有 CLK/DATA/CTRL 波形，也没有 74LV165/74LV595 器件；
  `clock_div` / `num` 只存储。寄存器阵列就是驱动的全部契约，这与上游 QEMU 给
  Aspeed 串行 GPIO 的粒度一致。
- **输入注入**：8 个 `uint32` QOM 属性 `input0`..`input7`（每组一个 32 位帧），
  `qom-set` 即可写入；等价于"165 链移位完成后的并行帧"。
- **输出**：`qdev_init_gpio_out()` 导出 256 根逻辑输出线（未连接时是空操作，
  留给将来的 595/LED 模型），同时 `READ_DATA` 提供寄存器级回读。
- **`MASK` / `REST_TOLERANT`**：按手册类型 `rw` 锁存并回读（`MASK` 的字段描述
  写 "Unused"，不与引脚模型耦合）。
- **`device-id`** 属性（`DEFINE_PROP_UINT8`）：0 = MST0、1 = MST1，qtest 用它
  在两个实例之间区分（与 `hw/ssi/dwc_ssi.c` 同一惯例）。不入迁移。
- **未定义偏移**（`0x124`–`0xFFF`）：`LOG_GUEST_ERROR` + 返回 0。
- **CRG 未建模**：时钟门控 `cpu0_sys_cfg_reg3[26:25]`（§3.1.11.97, p.155）与
  软复位 `soft_sgpio_mst_wdt_rst_n`（§3.1.11.196, p.192）都在 CRG，QEMU 里
  `0x0130_0000` 是 unimplemented 窗口，所以设备不受门控影响，`dc->reset` 是
  唯一的复位路径。

### 未建模

| 项 | 说明 |
|----|------|
| 移位时序 | 无 CLK/DATA/CTRL 波形，`clock_div` 不产生时钟 |
| 74LV165 / 74LV595 | 无器件模型；输入用 `inputN` 属性等价注入，输出用 `READ_DATA` 回读 |
| CRG 门控/软复位 | 见上一节 |

### 待确认

| # | 问题 | 当前处理 |
|---|------|----------|
| 1 | **寄存器布局以谁为准**：手册（`CONFG@0x0E0`、有 MASK）还是驱动（`CONFG@0x140`、无 MASK）？ | 按**手册**实现；驱动因此 probe 失败，已在上文记录 |
| 2 | `MASK` 语义：§3.42.2.58 字段描述写 "Unused"，但 p.20/21 特性列表写 "input signal masking（保持屏蔽前的状态）" | 按"**纯锁存、不影响引脚模型**"实现（用户决定保持 unused 语义） |
| 3 | SGPIO 的 PCLK 频率手册未给数值（只说明是 APB 分频） | FDT 用 `/fixed-clock-sgpio` = **37.037 MHz**（与本机 ACLINT/UART 一致），`bus-frequency = 1 MHz` → 驱动算出 `clock_div = 18`、SCLK ≈ 975 kHz |



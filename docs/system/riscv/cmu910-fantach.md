## FAN_TACH 风扇测速（`linkedsemi_tach`，手册里叫 `cap`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**（`hw/misc/linkedsemi_fantach.c`，qdev 类型 `linkedsemi-tach`）。
> 窗口 `0x4212_1000`（4 KiB）/ PLIC **130**（`cpu_cap_intr`），FDT 节点
> `cap@42121000`（`compatible = "linkedsemi,ls-cap"`）。
> 与相邻的 [FAN_PWM](cmu910-fanpwm.md)（`0x4212_0000` / IRQ 129）是一对。

### 命名：手册/驱动叫 `cap`，本仓库文件叫 `tach`

| 位置 | 名字 |
|------|------|
| 手册章节 | **3.33 FAN_TACH** |
| 地址映射（p.41） | **`cap`**（`0x42121000`） |
| 中断表（p.34） | `cpu_cap_intr` = **130**（e906 列 144） |
| 厂商驱动 | `linkedsemi-cap.c`，`compatible = "linkedsemi,ls-cap"` |
| QEMU | 文件/类型 `linkedsemi_fantach.c` / `linkedsemi-tach`，寄存器前缀 `LINKEDSEMI_R_TACH_*` |

只有 QEMU 这边的文件名和 qdev 类型用了 "tach"（与 `linkedsemi-pwm` 配对），
寄存器、FDT、中断全部沿用 `cap`。

### 手册特性（UM §1.3.32、§3.33，p.4009–4023）

- 16 通道片上转速计，基于 16 位计数器；
- 每通道有 **Cycle Time / Duty Cycle** 寄存器（就是 `tachN_high` / `tachN_low`）；
- 全局 8 位预分频 `pre_div`（捕获 tick = `pre_div + 1` 个 APB 时钟）；
- 每通道 3 个中断源：**end**（一次测量结束）、**err_high**、**err_low**（半脉冲超出
  16 位计数范围）；
- 48 个中断源拆成两组 24 位 bank，共用**一根**中断线。

### 地址与中断

| 项 | 值 | 出处 |
|----|----|------|
| 基址 / 窗口 | `0x4212_1000`，4 KiB | UM §3.1 地址映射（p.41，`cap`） |
| 中断 | **130** `cpu_cap_intr`（C908 列） | UM p.34；131 是 `cpu_jtagm1_intr` |
| APB 时钟 | 37 037 000 Hz | 与机器 timebase 一致，由 FDT `clock-frequency` 传给驱动 |
| FDT | `cap@42121000`，`linkedsemi,ls-cap` | 厂商驱动 `of_match` |

### 寄存器映射（§3.33.2，p.4009–4023，共 58 个寄存器）

全部寄存器**复位值为 0**；`0x000`、`0x00c`、`0x0f0` 之后无寄存器。

| 偏移 | 名称 | 访问 | 位域 |
|------|------|------|------|
| `0x004` | `pre_div` | RW | `[7:0]` "clock div"，捕获 tick = 值 + 1 个 APB 时钟 |
| `0x008` | `cnt_en` | RW | `[0]` 全部通道的计数器总闸 |
| `0x010` | `intr1_msk` | RW | `[23:0]`（tach0–7） |
| `0x014` | `intr1_clr` | **WO** | `[23:0]` 写 1 清，读回 0 |
| `0x018` | `intr1_stt` | RO | `[23:0]` = `intr1_raw & intr1_msk` |
| `0x01c` | `intr1_raw` | RO | `[23:0]` 粘滞原始状态 |
| `0x020` | `intr2_msk` | RW | `[23:0]`（tach8–15） |
| `0x024` | `intr2_clr` | **WO** | 同上 |
| `0x028` | `intr2_stt` | RO | 同上 |
| `0x02c` | `intr2_raw` | RO | 同上 |
| `0x030 + 4N` | `tachN_ctrl` | RW | `tach_mode[1]`、`tach_en[0]`（N = 0..15，`0x030`–`0x06c`） |
| `0x070 + 8N` | `tachN_high` | **RO** | `[15:0]`，高电平宽度（tick 数） |
| `0x074 + 8N` | `tachN_low` | **RO** | `[15:0]`，低电平宽度（tick 数） |


### 中断位布局（两组 24 位，同构）

| 位（组内） | 含义 | 触发条件 |
|-----------|------|----------|
| `n`（0–7） | `intrX_tachN_end` | 一次测量结束（见下文"end 在哪个沿"） |
| `n + 8` | `intrX_tachN_err_high` | 高电平宽度 > `0xffff × (pre_div+1)` 个 APB 时钟 |
| `n + 16` | `intrX_tachN_err_low` | 低电平宽度超过同一上限 |

- bank1（`intr1_*`）= **tach0–7**，bank2（`intr2_*`）= **tach8–15**；
- **组内位号是相对的**：手工手册在 bank2 表里写的是 `intr2_tach0..7_*`，但描述引用
  `intr2_tach8_end` / `intr2_tach8_err_*`。厂商驱动同样按 `ch % 8` 取位；
- 两组各有自己的 `msk` / `clr`，但**只有一根 IRQ 130**：片上把两个 bank 的
  `(raw & msk)` OR 起来送出，所以 ISR 必须读两个 `stt`。


### QEMU 模型怎么实现的

QEMU 里没有风扇引脚，所以模型用"合成风扇"代替真实捕获：

```c
total = 60 × clk_freq / (fan_rpm × 2 × (pre_div + 1))   // 一个脉冲的 tick 数
high  = total × fan_duty / 100                           // fan_duty 单位 %
low   = total - high                                     // 保证 high+low == total
```

- **一个** 设备级 `QEMUTimer`，固定每 **10 ms** 采样一次（`LINKEDSEMI_TACH_SAMPLE_NS`），
  给所有"已使能"的通道填 `high`/`low` 并置 `end`；
- 只有 `cnt_en[0] && tachN_ctrl.tach_en` 的通道参与；
- 半脉冲超过 `0xffff` 时寄存器饱和到 `0xffff`，对该段置 `err_high` / `err_low`，
  **并取代 end**（两者互斥）；占空比偏小/偏大时可能只有一段溢出，此时只报那一段；
- 中断只从 timer 回调里产生，**不在 MMIO 写入路径上同步触发**；
- `fan_duty` 不影响 guest 算出的 RPM（驱动只做 `high + low`，和不变）。


#### 三个属性（命令行可设）

| 属性 | 默认 | 说明 |
|------|------|------|
| `fan-rpm` | **0** | 0 = 没接风扇：不产生任何捕获，驱动 1 s 超时后 hwmon 报 `-EAGAIN` |
| `fan-duty` | **50** | 高电平占一个脉冲的百分比，合法 1–99（0/100 会让半周期为 0） |
| `clock-frequency` | 37037000 | 换算 tick 用，同时写进 FDT 给驱动 |

```bash
# 3000 rpm、占空比 30%
-global linkedsemi-tach.fan-rpm=3000 -global linkedsemi-tach.fan-duty=30
```

属性在 realize 之后不能再改（`DEFINE_PROP_UINT32` 没有 `realized_set_allowed`），
`fan-duty` 超出 1–99 会在 realize 时报错退出。

### 测试

#### 寄存器级 qtest（11 个用例，全部通过）

```bash
QTEST_QEMU_BINARY=./build/qemu-system-riscv64 \
    ./build/tests/qtest/linkedsemi-tach-test
# 或 meson test -C build --suite qtest-riscv64
```

| 用例 | 覆盖点 |
|------|--------|
| `reset-values` | 58 个寄存器复位值全 0 |
| `ctrl-and-read-only` | `tachN_ctrl` 只 2 位有效；`tachN_high/low` 只读；`pre_div` 8 位、`cnt_en` 1 位 |
| `interrupt-registers` | `msk` 24 位可读写、`clr` 读回 0、`stt`/`raw` 只读 |
| `capture` | 3000 rpm + `pre_div=36` → `high=low=5005`、`end` 置位、PLIC IRQ 130、写 1 清 |
| `capture-duty` | `fan-duty=30` → `high=3003`/`low=7007`，和仍为 10010 |
| `default-duty` | 不给 `fan-duty` 时按 50 % 切分（1000 rpm → 15015/15015） |
| `capture-error-low` | 50 rpm + duty 10 → 低电平溢出：`low=0xffff`、只置 `err_low` |
| `bank2` | tach8 走 `intr2` bit0，仍共用 IRQ 130 |
| `no-fan` | `fan-rpm=0`（默认）→ 永远不捕获 |
| `mask-gates-irq` | mask 关闭时 raw 累积但 IRQ 不动，打开 mask 立即拉起（电平） |
| `sample-needs-enables` | 必须 `cnt_en` 与 `tachN_en` 同时为 1 才采样 |

#### Linux 里验证

**A. 不用驱动：devmem 手动开通道（已实测）**

```sh
# 起机：合成风扇 3000 rpm，占空比用默认 50 %
qemu-system-riscv64 -M linkedsemi_c ... -global linkedsemi-tach.fan-rpm=3000
```

```sh
# 1. 复位值：全 0（没有驱动写过，所以不是"驱动写的"那些值）
devmem 0x42121004 32   # pre_div     0x00000000
devmem 0x42121008 32   # cnt_en      0x00000000
devmem 0x42121030 32   # tach0_ctrl  0x00000000
devmem 0x42121070 32   # tach0_high  0x00000000
devmem 0x4212101c 32   # intr1_raw   0x00000000

# 2. 手动使能：pre_div=36、cnt_en=1、tach0_en=1
devmem 0x42121004 32 36
devmem 0x42121008 32 1
devmem 0x42121030 32 1
sleep 1
devmem 0x42121070 32   # tach0_high  → 0x0000138D（5005）
devmem 0x42121074 32   # tach0_low   → 0x0000138D（5005）
devmem 0x4212101c 32   # intr1_raw   → 0x00000001（bit0 = tach0 end，粘滞）
devmem 0x42121018 32   # intr1_stt   → 0x00000000（mask 还没开）

# 3. 打 mask：电平中断立刻可见
devmem 0x42121010 32 1
devmem 0x42121018 32   # intr1_stt   → 0x00000001
devmem 0x4000001010 32 # PLIC pending word4 的 bit2 → 0x00000004

# 4. 停通道后写 1 清，IRQ 撤掉
devmem 0x42121030 32 0
devmem 0x42121014 32 0xffffff
devmem 0x4212101c 32   # intr1_raw   → 0x00000000
devmem 0x4000001010 32 # → 0x00000000

# 5. 第二组 bank：tach8（ctrl 0x050、high 0x0b0、intr2 0x020/0x024/0x028/0x02c）
devmem 0x42121020 32 1     # intr2_msk = tach8 end
devmem 0x42121050 32 1     # tach8_en
sleep 1
devmem 0x421210b0 32       # tach8_high → 0x0000138D
devmem 0x4212102c 32       # intr2_raw  → 0x00000001（组内 bit0）
devmem 0x42121028 32       # intr2_stt  → 0x00000001

# 6. 只读与空洞
devmem 0x42121070 32 0xdead  # 写 tach0_high
devmem 0x42121070 32         # → 仍 0x0000138D（写被丢弃）
devmem 0x42121014 32         # intr1_clr 读回 0x00000000（只写）
devmem 0x42121000 32         # 空洞 → 0x00000000
devmem 0x4212100c 32         # 空洞 → 0x00000000
```

实测对照（真实 guest，`-M linkedsemi_c` + 上述命令）：

| 场景 | `tach0_high` | `tach0_low` | 备注 |
|------|--------------|-------------|------|
| `fan-rpm=3000`（duty 默认 50） | `0x138D` = **5005** | `0x138D` = **5005** | 和 10010 |
| `fan-rpm=3000` + `fan-duty=30` | `0x0BBB` = **3003** | `0x1B5F` = **7007** | 和仍 10010，RPM 不变 |
| 不给 `fan-rpm`（默认 0） | `0` | `0` | 无风扇：使能了也不捕获 |


### 实现状态

- 模型：`hw/misc/linkedsemi_fantach.c` + `include/hw/misc/linkedsemi_fantach.h`；
  58 个寄存器、两个 24 位中断 bank、单个 10 ms 采样定时器、合成风扇；
- 机器侧：`linkedsemi_c_memmap[LINKEDSEMI_C_CAP]` + `linkedsemi_tach_create()`，
  FDT 节点 `cap@42121000` 带 `linkedsemi,cap-v2` / `channels`（16×1）/
  `prescaler = <36>` / `clock-frequency`；
- **已建模**：全部寄存器与空洞、`cnt_en` + `tach_en` 两级使能、`intrN_msk/clr/stt/raw`、
  两 bank OR 到一根 IRQ、`high`/`low` 按 `fan-duty` 切分、单段溢出 `err_*`、饱和写 `0xffff`；
- **未建模**：

  | 项目 | 说明 |
  |------|------|
  | 真实 tach 引脚 | QEMU 里没有引脚；等价功能由 `fan-rpm` 合成 |
  | `tach_mode` | 只存储不解释（周期采样模型里 end 沿没有可观察差别） |
  | 每通道独立转速/占空比 | 目前是全局一个 `fan-rpm` / `fan-duty` |
  | CRG 门控 | 时钟固定 37 037 000 Hz |


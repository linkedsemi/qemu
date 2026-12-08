## FAN_PWM 风扇 PWM（`linkedsemi_pwm`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现**（`hw/misc/linkedsemi_fanpwm.c`，qdev 类型 `linkedsemi-pwm`）。
> 窗口 `0x4212_0000`（4 KiB）/ PLIC **129**（`cpu_pwm_intr`），FDT 节点
> `pwm@42120000`（`compatible = "linkedsemi,ls-pwm"`）。
> 同章的 **FAN_TACH**（手册里叫 `cap`，`0x4212_1000` / PLIC **130**）已实现，
> 见 [FAN_TACH 设备文档](cmu910-fantach.md)。

### 手册特性（UM §1.3.31、§3.32，p.3987–4008）

- **16 个独立 PWM 通道**（`pwm0`–`pwm15`），共享一个 APB 时钟和 **一个** 中断输出；
- 每通道可编程：**周期** `pwmN_cyc`、**高低电平比较值** `pwmN_high`、
  输出极性 `pwmN_ctrl.pol`、计数模式 `pwmN_ctrl.mode`（0 = 只向上计数，
  1 = 向上再向下）、DMA 请求间隔 `pwmN_num`；
- 全局 **8 位预分频** `pwm_pre_div`（分频系数 = `pwm_pre_div + 1`）；
- 中断：每通道 **start**（每 `pwmN_num` 个 PWM 周期一次）和 **end**
  （通道停止输出时）两个事件，经 `intr_msk` 屏蔽后汇成一条电平中断；
- 支持 DMA：`pwmN_ctrl.dma_en` 打开后，每 `pwmN_num` 个周期发一次请求，
  可用 DMA 连续改写周期/占空比而不用 CPU 参与。

> **注意手册的模块名**：章标题是 `FAN_PWM`，但寄存器/中断信号名是 `pwm*`
> （`cpu_pwm_intr`），相邻的测速模块章标题是 `FAN_TACH`、寄存器前缀却是 `cap`。
> 本仓库的 qdev 类型因此叫 `linkedsemi-pwm`，文件名保留 `linkedsemi_fanpwm.c`
> 以便与 `linkedsemi_fantach.c` 成对。

### 地址与中断

| 项 | 值 | 出处 |
|----|----|------|
| 基址 / 窗口 | `0x4212_0000`，4 KiB | UM §3.1 地址映射（p.41，`fan_pwm_s`） |
| 中断 | **129** `cpu_pwm_intr`（C908 列） | UM p.31–34 |
| APB 时钟 | `pwm_apb_clk` = **37.037 MHz** | UM §3.1，与机器 timebase 一致 |
| FDT | `pwm@42120000`，`linkedsemi,ls-pwm` | 厂商驱动 `linkedsemi-pwm.c` 的 `of_match` |

### 寄存器映射（§3.32.2，p.3987–4008，共 70 个寄存器）

全部寄存器**复位值为 0**。

| 偏移 | 名称 | 访问 | 位域 |
|------|------|------|------|
| `0x000` | `pwm_en` | RW / WO | `pwmN_en[15:0]`（写 1 使能）、`pwmN_dis[31:16]`（写 1 关闭，**读回 0**） |
| `0x004` | `pwm_pre_div` | RW | `pwm_pre_div[7:0]`，分频 = 值 + 1 |
| `0x008` | — | — | 空洞（读 0） |
| `0x00c` | — | — | 空洞（读 0） |
| `0x010` | `intr_msk` | RW | 每通道 2 位，bit `2n` = start、`2n+1` = end |
| `0x014` | `intr_clr` | **WO** | 写 1 清 `intr_raw` 对应位，**读回 0** |
| `0x018` | `intr_stt` | RO | `intr_raw & intr_msk` |
| `0x01c` | `intr_raw` | RO | 粘滞的原始状态 |
| `0x020 + 4N` | `pwmN_ctrl` | RW | `dma_en[0]`、`mode[1]`、`cmp[2]`、`pol[3]`（其余位读 0） |
| `0x060 + 16N` | `pwmN_cyc` | RW | `[15:0]`，一个 PWM 周期的预分频后时钟数 |
| `0x064 + 16N` | `pwmN_high` | RW | `[15:0]`，高电平比较值 |
| `0x068 + 16N` | `pwmN_num` | RW | `[7:0]`，每多少个 PWM 周期发一次 start / DMA 请求 |
| `0x06c + 16N` | — | — | 空洞（读 0） |

中断位分布（16 通道 × 2）：bit `2n` = `pwmN` start，bit `2n+1` = `pwmN` end。

> 厂商驱动只清低 24 位（`writel(0xffffff, LS_PWM_INTR_CLR)`），但手册给全了
> 16 个通道，所以模型**实现了全部 32 位**；驱动的 `0xffffff` 只覆盖 pwm0–pwm11，
> 属于驱动 bug（见下文"与驱动的差异"）。

### 输出周期与中断周期

```
PWM 周期   = pwmN_cyc × (pwm_pre_div + 1) × [2 if pwmN_ctrl.mode] / f_pwm_apb
start 间隔 = max(pwmN_num, 1) × PWM 周期
end 事件   = 通道由"正在输出"变为"不输出"的瞬间（关闭优先）
```

`f_pwm_apb` = 37.037 MHz，`pwm_pre_div = 0` 时的典型值：

| 目标 | `pwmN_cyc` | 实际频率 | 占空比步进 |
|------|-----------|----------|-----------|
| 25 kHz（风扇常用） | `1481` | 25.008 kHz | 0.0675 % |
| 1 kHz | `pwm_pre_div = 24` + `1481` | 1.0003 kHz | 0.0675 % |
| 最低 | `pwm_pre_div = 255`，`cyc = 0xffff` | ≈ 2.21 Hz | — |

`pwmN_num` 决定 start 中断频率（以 25 kHz 为例）：

| `pwmN_num` | start 间隔 | 中断频率 |
|-----------|-----------|----------|
| 0 / 1 | 39.99 µs | 25 kHz（基本不可用） |
| 25 | 1.000 ms | 1 kHz |
| **100** | **3.999 ms** | **250 Hz**（软启动斜坡常用档） |
| 250 | 9.997 ms | 100 Hz |


### 测试

```bash
# 寄存器级 qtest（11 个用例）
QTEST_QEMU_BINARY=./build/qemu-system-riscv64 \
    ./build/tests/qtest/linkedsemi-pwm-test
# 或经 meson：meson test -C build --suite qtest-riscv64
```

guest 里（真实 Linux）的验证方法见下一节「从 Linux 里验证」。

trace 只注册了读/写两个事件：

```bash
qemu-system-riscv64 -M linkedsemi_c ... \
    -trace 'enable=linkedsemi_pwm_*' -trace file=/tmp/pwm.trace
```

```
linkedsemi_pwm_write offset 0x004 value 0x00000000   # pwm_pre_div = 0
linkedsemi_pwm_write offset 0x060 value 0x000005c9   # pwm0_cyc = 1481
linkedsemi_pwm_write offset 0x000 value 0x00000001   # pwm0_en = 1
linkedsemi_pwm_read  offset 0x01c value 0x00000001   # intr_raw: pwm0 start
```

### 从 Linux 里验证（真实 guest）

固件包（`$LEDSEMI_FW_DIR`，默认 `~/qemu-dev/firm`）里的内核**带**这个驱动，但编译成
**模块**，而 initramfs 里没有 `.ko`，所以 guest 起来后驱动不会加载：

| 证据 | 实测结果 |
|------|----------|
| `zcat /proc/config.gz` | `CONFIG_PWM=y`、`CONFIG_LINKEDSEMI_PWM=m` |
| `Image` 里的字符串 | 没有 `linkedsemi,ls-pwm` / `Linkedsemi PWM`（模块不在内核镜像里） |
| `~/qemu-dev/firm` | 没有任何 `.ko` |
| `dmesg \| grep -c pwm` | `0` |
| `ls /sys/class/pwm` | 空（sysfs 在，但没有 pwmchip） |
| `ls /sys/bus/platform/drivers \| grep -i pwm` | 空 |
| `/proc/device-tree/soc/pwm@42120000/compatible` | `linkedsemi,ls-pwm`（QEMU 生成的 FDT 有节点，`clock-frequency` = `0x023523c8` = 37037000） |

厂商 DTB（`evb_ls2010-linux.dtb`）里**没有** pwm 控制器节点（只有 `pwm0-default-state`
之类的 pinctrl 组），所以 `-dtb` 启动反而测不到节点，必须用机器自己生成的 FDT。

因此有两条路：

1. **打模块（验证驱动路径）**：从厂商内核树用 `CONFIG_LINKEDSEMI_PWM=m` 编出
   `linkedsemi-pwm.ko`，放进 initramfs 的 `/lib/modules/<ver>/`，guest 里
   `insmod linkedsemi-pwm.ko`，应看到 `Linkedsemi PWM: 8 channels at 37037000 Hz`。
   内核确实带 PWM sysfs（`Image` 里有 `npwm` / `unexport` 字符串），所以之后：

   ```sh
   ls /sys/class/pwm/                      # pwmchip0
   echo 0 > /sys/class/pwm/pwmchip0/export
   ls /sys/class/pwm/pwmchip0/pwm0/        # period duty_cycle enable polarity
   echo 40000   > /sys/class/pwm/pwmchip0/pwm0/period      # 25 kHz
   echo 20000   > /sys/class/pwm/pwmchip0/pwm0/duty_cycle  # 50 %
   echo 1       > /sys/class/pwm/pwmchip0/pwm0/enable
   # 对照：cyc 应变成 1481、high 740、en bit0 = 1（最终都会落到 `cyc`/`high` 寄存器）
   cat /sys/kernel/debug/pwm 2>/dev/null
   ```
2. **直接读写寄存器（验证 QEMU 模型，当前固件即可）**：用 `devmem`。

> `devmem` **务必带 `32`**：rv64 上 busybox `devmem` 默认按 8 字节访问，会变成两次
> 4 字节 MMIO 访问，读相邻寄存器时会混在一起。

#### devmem 脚本（模型级验证，已验证输出）

```sh
# ---- 0. 复位值，全部 0 ----
devmem 0x42120000 32            # pwm_en      0x00000000
devmem 0x42120004 32            # pwm_pre_div 0x00000000
devmem 0x42120008 32            # 空洞        0x00000000
devmem 0x42120010 32            # intr_msk    0x00000000
devmem 0x42120014 32            # intr_clr    0x00000000（只写，读回 0）
devmem 0x42120018 32            # intr_stt    0x00000000
devmem 0x4212001c 32            # intr_raw    0x00000000
devmem 0x4212006c 32            # 空洞        0x00000000

# ---- 1. pwm_en 的 en / dis 语义 ----
devmem 0x42120000 32 9          # en0 | en3
devmem 0x42120000 32            # 0x00000009
devmem 0x42120000 32 0          # 写 0 不清使能（写 1 置位语义）
devmem 0x42120000 32            # 0x00000009
devmem 0x42120000 32 0x10000    # dis0
devmem 0x42120000 32            # 0x00000008
devmem 0x42120000 32 0x10001    # en0 与 dis0 同写：关闭优先
devmem 0x42120000 32            # 0x00000000

# ---- 2. 通道寄存器存储与位宽 ----
devmem 0x42120020 32 0xf        # pwm0_ctrl
devmem 0x42120020 32            # 0x0000000F（只 4 位有效）
devmem 0x42120060 32 1481       # pwm0_cyc  = 1481 → 25 kHz
devmem 0x42120060 32            # 0x000005C9
devmem 0x42120064 32 740        # pwm0_high = 740
devmem 0x42120064 32            # 0x000002E4
devmem 0x42120068 32 100        # pwm0_num  = 100
devmem 0x42120068 32            # 0x00000064

# ---- 3. start 中断（每 num 个 PWM 周期一次）+ PLIC ----
devmem 0x42120020 32 0          # ctrl = 0（mode 0）
devmem 0x42120060 32 1481       # cyc
devmem 0x42120068 32 1          # num = 1 → 40 µs 一次
devmem 0x42120010 32 1          # intr_msk = pwm0 start
devmem 0x42120014 32 0xffffffff # intr_clr：清全部
devmem 0x4212001c 32            # 0x00000000   ← 使能前没有事件
devmem 0x4000001010 32          # 0x00000000   ← PLIC pending word4
devmem 0x42120000 32 1          # 使能 pwm0
sleep 1
devmem 0x4212001c 32            # 0x00000001   ← intr_raw bit0 = pwm0 start
devmem 0x42120018 32            # 0x00000001   ← intr_stt = raw & msk
devmem 0x4000001010 32          # 0x00000002   ← PLIC pending bit1 = IRQ 129

# ---- 4. 屏蔽 / 取消屏蔽（电平中断）----
devmem 0x42120010 32 0          # 关 mask
devmem 0x4212001c 32            # 0x00000001   ← raw 继续累积
devmem 0x42120018 32            # 0x00000000   ← stt 被屏蔽
devmem 0x4000001010 32          # 0x00000000   ← 中断线撤销
devmem 0x42120010 32 1          # 重新打开 mask
devmem 0x42120018 32            # 0x00000001   ← 立刻变 1（电平语义）
devmem 0x4000001010 32          # 0x00000002   ← 中断线立刻拉起

# ---- 5. 关闭产生 end 中断 ----
devmem 0x42120014 32 0xffffffff # 先清状态
devmem 0x42120010 32 3          # mask = start | end
devmem 0x42120000 32 0x10001    # dis0
devmem 0x42120000 32            # 0x00000000   ← 通道已关
devmem 0x4212001c 32            # 0x00000003   ← bit1 = end（bit0 是刚才又到期的 start）
devmem 0x42120018 32            # 0x00000003
devmem 0x4000001010 32          # 0x00000002
devmem 0x42120014 32 0x2        # 只清 end 位
devmem 0x4212001c 32            # 0x00000001   ← 写 1 清是按位生效

# ---- 6. 只读寄存器与空洞 ----
devmem 0x4212001c 32 0xffffffff # 写 intr_raw
devmem 0x4212001c 32            # 不变（写被丢弃）
devmem 0x42120018 32 0xffffffff # 写 intr_stt
devmem 0x42120018 32            # 不变
devmem 0x42120014 32            # 0x00000000（intr_clr 只写）
devmem 0x42120008 32            # 0x00000000（空洞）
```


### 数据来源与解析产物

- 手册：§1.3.31（特性）、§3.32（p.3987–4008，70 个寄存器 / 245 个字段）、
  中断表 p.31–34、地址映射 p.41、`pwm_apb_clk`（§3.1）；
- 结构化数据：`.manual-cmu910/fanpwm-regs.json`、`fanpwm-fields.tsv`、
  `fanpwm-report.md`（`scripts/manual/regparse.py --section 3.32` 生成，70/70）；
- 驱动：`data-sheet/drivers/linkedsemi-pwm.c`（寄存器偏移与模型逐项一致）。

### 实现状态

- 模型：`hw/misc/linkedsemi_fanpwm.c` + `include/hw/misc/linkedsemi_fanpwm.h`。
  16 通道，每通道一个 `QEMUTimer`（`QEMU_CLOCK_VIRTUAL`）产生 start 节拍，
  `end` 由关闭动作同步产生；
- 机器侧：`linkedsemi_c_memmap[LINKEDSEMI_C_PWM]` + `linkedsemi_pwm_create()`
  （与 `linkedsemi_rtc_create` / `linkedsemi_wdt_create` 同风格）；FDT 节点带
  `clock-frequency = <37037000>`、`prescaler = <0>`、
  `linkedsemi,num-channels = <8>`；
- **已建模**：全部寄存器与空洞、`pwm_en` 的 en/dis 语义、`intr_msk` /
  `intr_clr`（写 1 清）/ `intr_stt`（`raw & msk`）/ `intr_raw`、
  每通道 start 节拍与 end 事件、电平中断；
- **实测（真 guest，`devmem`，见上一节）**：复位值全 0；`en` 写 1 置位 / `dis`
  写 1 清 / 同写 dis 优先 / 写 0 不清；`ctrl` 只 4 位、`cyc`/`high` 16 位、`num`
  8 位有效；使能后 `intr_raw` bit0 置位、`intr_stt = raw & msk`、PLIC pending
  word4 bit1（`0x4000_0010_10` = `0x2`）；`msk = 0` 时 `raw` 继续累积但 `stt`
  和中断线都归零，重新打开 mask 立刻恢复（电平语义）；关闭通道产生 end（bit1）；
  `intr_clr` 按位生效；`intr_raw` / `intr_stt` 写入被丢弃；`intr_clr` 读回 0；空洞读 0；
- **未建模**：

  | 项目 | 说明 |
  |------|------|
  | PWM 波形 | 引脚在 QEMU 里不可观察，`pol` / `cmp` / `high` 只作存储，`mode` 只影响周期 |
  | DMA 请求 | `pwmN_ctrl.dma_en` + `pwmN_num` 的请求线没有 SoC 侧握手定义 |
  | CRG 门控 | `pwm_apb_clk` 的门控/选源在 CRG 里，未建模，时钟固定 37 037 000 Hz |

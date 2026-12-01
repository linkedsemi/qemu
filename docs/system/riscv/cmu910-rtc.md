## RTC 实时时钟（`linkedsemi_rtc`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

RTC 是 Linkedsemi 的独立计时模块，寄存器窗口位于 `0x4212_6000`：PLIC 中断号 116，
设备树 compatible 为 `linkedsemi,ls-rtc`。只接受 32 位访问；窗口内其余地址未实现
（读返回 0）。

**手册特性（UM 3.30）**

- 直接挂在 APB 总线上；
- 参考时钟为内部 RC 32 kHz；
- 计数域：秒 `0-59`、分 `0-59`、时 `0-23`、日 `1-28/29/30/31`（**0 无意义**）、
  月 `1-12`、年（**2000 基**，2026 → 26）；
- 闹钟：可软件编程的闹钟中断。

### 寄存器映射

| 偏移 | 名称 | 访问 | 复位值 | 位域 |
|------|------|------|--------|------|
| `0x000` | `rtc_ctrl` | RW | `0x10` | `rtc_en[0]`、`calib_en[1]`、`rtc_alarm_en[2]`、`set_tggl[3]`、`intr_clr[4]` |
| `0x004` | `rtc_calib` | RW | `0` | `cyc_1hz_m1[19:0]`、`calib_cyc[31:24]` |
| `0x008` | `rtc_set_tgt0` | RW | `0` | `sec[5:0]`、`min[13:8]`、`hour[20:16]`、`day[28:24]` |
| `0x00C` | `rtc_set_tgt1` | RW | `0` | `week[2:0]`、`mon[7:4]`、`year[15:8]` |
| `0x010` | `rtc_cur0` | RO | `0x0101_0101` | 位域布局同 `rtc_set_tgt0` |
| `0x014` | `rtc_cur1` | RO | `0x0000_0111` | 位域布局同 `rtc_set_tgt1` |
| `0x018` | `rtc_intr` | RO | `0` | `intr[0]` |

保留位读为 0，写入被忽略。

### 行为说明

- **时间基准**：模型维护一个相对 QEMU `rtc_clock`（`-rtc clock=host|vm|rt`）的偏移量
  `diff`，即"客户机时间 = `rtc_clock` + `diff`"。读 `rtc_cur0/1` 时按该基准重新计算
  日历；`rtc_en = 0` 冻结计数，重新使能后从冻结值继续走。
- **设置时间**：只写 `rtc_set_tgt0/1` 不会生效；把 `rtc_ctrl.set_tggl` 写成 **1**
  就会把设定值一次性装载进日历。该位是**写 1 触发、读回自清**的脉冲位（驱动用
  "读 `rtc_ctrl` → 或上 `set_tggl` → 写回"的读-改-写方式，且从不主动清零，按电平
  边沿建模会让第二次 `hwclock -w` 失效）。装载**不要求 `rtc_en = 1`**：厂商驱动
  `rtc-ls2010` 的写入序列是"关 `rtc_en` → 写 `set_tgt` → 置 `set_tggl` → 重开
  `rtc_en`"，模型在停表状态下同样装载，并把结果同步为新的冻结基准（否则随后的
  `rtc_en 0 → 1` 会把刚装入的时间覆盖回旧值）。
- **字段编码**（UM 3.30：秒 0-59、分 0-59、时 0-23、日 1-28/29/30/31、月 1-12、
  年 2000 基）：寄存器直接存 **0 基**的 `sec`/`min`/`hour`、**1 基**的 `day`/
  `mon`，`year` 是**相对 2000 的偏移**（2026 年 → 26）。例如 2026-11-26
  03:00:58（周四）在 `rtc_cur0/1` 里是 `cur0 = 0x1a03_003a`、`cur1 = 0x0000_1ab4`。
- **非法字段（WARL）**：手册规定日 0 无意义、月必须在 1-12，所以装载
  `rtc_set_tgt` 时 `day = 0` 按 1 装载、`month = 0` 按 1 月装载，并记
  `guest error`；读出侧不会出现 0 日（`rtc_cur` 恒为 1-31）。
- **闹钟**：`rtc_alarm_en = 1` 后，模型装载一次性定时器，比较
  `sec/min/hour/day/mon/year`（**不比较 `week`**）。到点置位 `rtc_intr[0]` 并拉高
  PLIC 中断 116；写 `rtc_ctrl.intr_clr = 1` 可同时清除状态位和中断线，定时器不会
  自动重装。
- **使能门控**：`rtc_en = 0` 时不产生闹钟中断，并撤销已装载的定时器（手册原文：
  "the RTC counter will stop"、"when the RTC is running"）。
- **读回的 `week`**：由日期推导（`tm_wday`，周日 = 0），因此写入
  `rtc_set_tgt1.week` 的值不会出现在 `rtc_cur1` 里。驱动 `rtc-ls2010` 写时给
  `week` 传 `tm_wday + 1`、读时按原值使用，模型用"按日期推导"正好抵消了写侧的 +1，
  实测 `hwclock -w` 后星期读数正确。
- **复位值**：`rtc_ctrl = 0x10`（`intr_clr` 复位为 1），`rtc_cur0/1` 各字段复位为 1，
  其余寄存器为 0。

### trace

设备在 `hw/rtc/trace-events` 里注册了 12 个事件（编译期零开销，运行时用 `-trace`
打开）：

| 事件 | 参数 | 用途 |
|------|------|------|
| `linkedsemi_rtc_read` | `offset`、`value` | 每次寄存器读（驱动读 `rtc_cur0/1` 的行为） |
| `linkedsemi_rtc_write` | `offset`、`value` | 每次寄存器写（含 `rtc_en`、`set_tggl`） |
| `linkedsemi_rtc_guest_time` | `diff`、年月日时分秒 | 读 `rtc_cur0/1` 时重算出的客户机日历 |
| `linkedsemi_rtc_load` | `diff`、年月日时分秒 | `set_tggl` 装载完成后的新日历 |
| `linkedsemi_rtc_freeze` / `linkedsemi_rtc_resume` | `frozen_diff` / `diff` | `rtc_en` 1→0 冻结 / 0→1 恢复 |
| `linkedsemi_rtc_enable` | `rtc_en`、`alarm_en` | 使能位变化 |
| `linkedsemi_rtc_alarm_schedule` / `_cancel` / `_raised` | `delta_ns` / - / - | 闹钟排程、撤销、到点 |
| `linkedsemi_rtc_intr_clear` / `linkedsemi_rtc_reg_reset` | - / - | `intr_clr` 清中断 / 复位 |

启用方式（`-msg timestamp=on` 会给每行加上 `tid@时间戳:` 前缀）：

```bash
qemu-system-riscv64 -M linkedsemi_c -cpu c908v -smp 4 -m 4G \
    -bios fw_dynamic.bin -kernel Image -initrd busybox.cpio \
    -append "root=/dev/ram rdinit=/init" \
    -device loader,file=zero_stage_boot.bin,addr=0x00c03f8000 \
    -nographic \
    -msg timestamp=on \
    -trace 'enable=linkedsemi_rtc_*' -trace file=/tmp/rtc.trace
```

- 列出全部事件：`-trace help | grep linkedsemi_rtc`
- 屏蔽某个噪音事件：`-trace events=ev.txt`，文件里写 `-linkedsemi_rtc_alarm_cancel`
- 等价写法：`-D /tmp/qemu.log -d trace:linkedsemi_rtc_*`

一次 `hwclock -w`（`date -s "2030-12-31 23:59:40"` 之后）的实际输出：

```
read   offset 0x000 value 0x00000001
write  offset 0x000 value 0x00000000
freeze rtc_en 1->0, frozen_diff 0: 2026-11-26 08:06:46
write  offset 0x000 value 0x00000010
intr_clear INTR cleared by rtc_intr_clr
write  offset 0x000 value 0x00000000
write  offset 0x008 value 0x1f183c29
write  offset 0x00c value 0x000082c3
write  offset 0x000 value 0x00000008
load   set_tggl loaded, diff 129311574: 2030-12-31 23:59:40
write  offset 0x000 value 0x00000009
load   set_tggl loaded, diff 129311574: 2030-12-31 23:59:40
enable rtc_en 1 alarm_en 0
guest_time diff 129311574: guest time 2030-12-31 23:59:40
```

判读：

| 现象 | 结论 |
|------|------|
| `guest_time` 里的日期随启动推进 | 走时正常 |
| `guest_time` 的秒值长期不变 | `rtc_en = 0`（停表或被冻结） |
| `load ... <t>` 中的 `<t>` 等于写入值 | `set_tggl` 装载生效 |
| 第二次 `load` 的 `diff` 与第一次相同 | 替换基准，没有累加漂移 |
| 只有 `read`/`write`、没有 `load` | 驱动没触发 `set_tggl` |

### 测试

**设备级（qtest，无需内核）** —— `tests/qtest/linkedsemi-rtc-test.c`：

| 用例 | 覆盖点 |
|------|--------|
| `reset-values` | 复位值：`rtc_ctrl = 0x10`、`rtc_cur0/1` 各字段为 1 |
| `read-only-regs` | `rtc_cur0/1`、`rtc_intr` 的写入被丢弃 |
| `set-time` | `set_tggl` 装载 `set_tgt0/1` |
| `time-advances` | `rtc_en = 1` 时随虚拟时钟推进 |
| `alarm-irq` | 到点置 `rtc_intr[0]` 并拉高 PLIC 116，`intr_clr` 清除 |
| `alarm-gated-by-enable` | `rtc_en = 0` 时不产生闹钟中断 |
| `set-time-twice` | 触发位读回自清；连续两次装载都生效且为替换基准 |
| `load-while-stopped` | `rtc_en = 0` 时装载（厂商驱动的实际序列） |
| `alarm-after-time-jump` | 闹钟按客户机时间而不是 host 时间比较 |
| `stop-and-resume` | 停表冻结，重新使能从冻结值继续 |
| `warl-invalid-fields` | `day = 0` 装载为 1 日、`month = 0` 装载为 1 月（手册的非法值 WARL 处理） |

```bash
# 只跑 RTC
ninja -C build tests/qtest/linkedsemi-rtc-test
(cd build && QTEST_QEMU_BINARY=./qemu-system-riscv64 \
     ./tests/qtest/linkedsemi-rtc-test)

# 整个 riscv64 qtest 套件
meson test -C build --suite qtest-riscv64
```

**系统级（真 Linux + 厂商驱动）** —— 启动后做写入-读回环：

```bash
~ # hwclock -r
Thu Nov 26 08:06:43 2026  0.000000 seconds
~ # date -s "2030-12-31 23:59:40" && hwclock -w && hwclock -r
Tue Dec 31 23:59:42 2030  0.000000 seconds
~ # cat /sys/class/rtc/rtc0/date; cat /sys/class/rtc/rtc0/time
2030-12-31
23:59:44
```

判定标准：`hwclock -r` 成功（而不是 `Invalid argument`）、`hwclock -w` 之后读回
值等于写入值（允许 1–2 秒偏差）。闹钟可用
`echo +N > /sys/class/rtc/rtc0/wakealarm` 编程，`/proc/driver/rtc` 的
`alarm_IRQ` 会随之在 `yes`/`no` 之间切换。配合上面的 trace 可逐笔对照驱动行为。

**系统级（avocado，真内核 + 厂商驱动）** —— 上述流程已经自动化在
`tests/avocado/machine_riscv_linkedsemi.py`（两个用例，共用 `LinkedsemiMachine`
基类）：

- `test_rtc_hwclock`（约 17 秒）：`hwclock -r` 成功 → `date -s … && hwclock -w &&
  hwclock -r` 读回写入值 → 再写一次并读回（`set_tggl` 脉冲语义回归）；
- `test_rtc_alarm`（约 26 秒）：`echo +6 > /sys/class/rtc/rtc0/wakealarm` 之后
  `wakealarm` 读回 epoch、`/proc/driver/rtc` 显示 `alarm_IRQ: yes`；等 9 秒后
  `wakealarm` 变空、`alarm_IRQ: no`，说明驱动的中断处理已消费该闹钟（寄存器级
  的 `rtc_intr` / PLIC 电平由 qtest 的 `alarm-irq` 覆盖）；
- 素材（`fw_dynamic.bin`/`Image`/`busybox.cpio`/`zero_stage_boot.bin`）不入库，
  从 `$LEDSEMI_FW_DIR` 读取（默认 `~/qemu-dev/firm`），缺失时测试 `cancel()`
  （skip，不 fail）；
- tags：`accel:tcg`、`arch:riscv64`、`machine:linkedsemi_c`、`cpu:c908v`；
  只关闭 QMP（测试只需要串口）；
- 两个用例合计约 45 秒。

```bash
# 首次：把 avocado 装进 build/pyvenv（需要能访问 PyPI 或其镜像）
make check-venv

# 跑这一个测试
LEDSEMI_FW_DIR=$HOME/qemu-dev/firm \
    make check-avocado AVOCADO_TESTS=tests/avocado/machine_riscv_linkedsemi.py
```

> **Python 版本提醒**：avocado 88.1（QEMU 8.2 允许的上限是 `<93.0`）不支持
> Python ≥ 3.13 —— `pipes` / `imp` 已被移除，3.14 又把 multiprocessing 的默认
> start method 从 `fork` 改成了 `forkserver`（avocado 的 Job 对象无法 pickle），
> 而且 `avocado/plugins/assets.py` 用了 3.12 起已删除的 `ast.Str`，会打印
> `Error running method "pre_tests" of plugin "fetchasset": module 'ast' has no
> attribute 'Str'`（无害，但很扎眼）。本机是在 `build/pyvenv` 里用 `pipes.py` /
> `imp.py` shim、`ast.Constant` 替换 `ast.Str`、并在 `avocado/__init__.py` 里强制
> `fork` 解决的；CI 建议使用 Python ≤ 3.12 的镜像，或在镜像里预装打好补丁的 venv。

### 给 Linux 驱动开发者的注意事项

- 驱动匹配 `linkedsemi,ls-rtc`；设备树节点只带一个中断（PLIC 116）。目前**没有
  `clocks`、`linkedsemi,syscfg`、`linkedsemi,rtc-clk-src` 属性**：RTC 的两路时钟
  （APB 访问时钟、32.768 kHz 计数时钟）都由 `cpu0_sys_cfg`（`0x0130_0000`）控制，
  而这个 CRG 模块尚未建模。厂商驱动在缺少 `linkedsemi,syscfg` 时按设计跳过 CRG
  初始化、假设时钟已在运行（`dmesg` 里不会出现 `RTC clock source ... gate
  enabled`），因此模型侧也不需要门控逻辑。
- 若要连时钟门控一起验证，需要同时做三件事：建模 `cpu0_sys_cfg`（APB 门控
  `0x188` bit18、计数时钟选源 `0x0d8` / 门控 `0x0dc`、软复位 `0x148` bit7）、在 RTC
  模型里让 `gate = 0` 时读回 0、在 FDT 里补上 `syscon@1300000` 节点与
  `linkedsemi,syscfg` / `linkedsemi,rtc-clk-src` 属性。只改其中一项会得到"驱动以为
  开了钟但模型不响应"的假象。
- 只使用 32 位 MMIO 访问（非对齐访问会被模型拒绝）。
- `year` 字段是**2000 基**（2026 → 26），`sec`/`min`/`hour` 是 **0 基**计数，
  `day`/`mon` 是 **1 基**（日 0 无意义）。驱动需按此换算：
  `tm_year = YEAR + 100`、`YEAR = tm_year - 100`。
- 写时间不必先开 `rtc_en`：`set_tggl` 写 1 即装载，停表状态下同样生效（见上文
  "设置时间"）。
- 闹钟：驱动走标准 RTC class 接口，`echo +N > /sys/class/rtc/rtc0/wakealarm`
  即写 `rtc_set_tgt0/1` 并置 `rtc_alarm_en`；到点后驱动中断处理读 `rtc_intr`、
  写 `intr_clr` 清除，`wakealarm` 随即变空（`/proc/driver/rtc` 回到
  `alarm_IRQ: no`）。模型侧是一次性定时器，比较 `sec/min/hour/day/mon/year`
  （**不比较 `week`**）。端到端由 avocado 的 `test_rtc_alarm` 覆盖，寄存器与
  PLIC 电平由 qtest 的 `alarm-irq` 覆盖。

### 尚未实现（TODO）

| 项目 | 现状 / 影响 |
|------|-------------|
| 校准（`calib_en`、`calib_cyc`、`cyc_1hz_m1`） | 仅保存寄存器值；模型恒按 `rtc_clock` 的 1 Hz 走时，不模拟频偏。 |
| 迁移（`dc->vmsd`） | 缺失，设备会阻塞迁移。需要 `reg[]`、`diff`、`frozen_diff`、各使能标志与定时器。 |
| `dc->unrealize` | `timer_new_ns()` 没有对应的 `timer_free()`（反复 realize 会泄漏）。 |
| CRG 联动 | `cpu0_sys_cfg`（`0x0130_0000`）控制 RTC 的计数时钟选源/门控（`0x0d8`/`0x0dc`）、APB 访问时钟门控（`0x188` bit18，复位值 0 = 关门）和 RTC 软复位（`0x148` bit7，复位值 `0xFFFF_FFFF` = 已解除）。这些都未建模，模型假设时钟始终在运行。 |
| `wakeup-source` | 设备树未声明 `wakeup-source`，guest 侧也没有 suspend 支持，因此只能验证"闹钟中断被驱动处理"，无法验证真正的系统唤醒。 |
| year 基（驱动侧） | 模型按 UM 3.30 存**相对 2000** 的 `year`；当前 `rtc-ls2010` 仍按 `tm_year`（1900 基）解码，需改为 `tm_year = YEAR + 100` / `YEAR = tm_year - 100`，否则 `hwclock -r` 返回 `EINVAL`。 |
| `week` 语义 | 由日期推导，而非从 `rtc_set_tgt1.week` 装载；读取结果与驱动写入的 `tm_wday + 1` 互补，实测一致。 |

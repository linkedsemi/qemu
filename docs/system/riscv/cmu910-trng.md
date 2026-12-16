## NIST TRNG（`hw/misc/linkedsemi_trng.c`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现并接入** —— 模型、机器接线（`0x0111_2000` / IRQ 142 / FDT 节点）
> 
>| 项 | 值 |
> |----|----|
> | 窗口 | `nist_trng` = `0x0111_2000`–`0x0111_2FFF`（4 KiB，AHB `CPU0_SYS`） |
> | 中断 | `cpu_nist_trng_intr` = **142** |
> | FDT 节点 | `/soc/trng@1112000`，`compatible = "linkedsemi,ls-dwtrng"`，`status = "okay"` |
> | 规模 | **45 寄存器 / 85 字段**（`regparse` 校验 45/45） |

### 寄存器映射

| 分组 | 偏移 | 寄存器 | 访问 |
|------|------|--------|------|
| 控制/状态 | `0x000` `0x004` `0x008` `0x00C` | `CTRL` `MODE` `SMODE` `STAT` | rw / rw / rw / ro |
| 中断 | `0x010` `0x014` `0x018` | `IE` `ISTAT` `ALARMS` | rw / **w1c** / w1c（模型口径，见待确认 8） |
| 标识 | `0x01C` `0x020` | `COREKIT_REL` `FEATURES` | ro / ro |
| 随机数 | `0x024`–`0x030` | `RAND0..3`（共 128 位） | ro |
| 噪声分析 | `0x034`–`0x070` | `NPA_DATA0..15`（64 B） | rw |
| seed | `0x074`–`0x0A0` | `SEED0..11`（384 位） | rw |
| 间接访问 | `0x0A4`–`0x0B0` | `IA_RDATA` `IA_WDATA` `IA_ADDR` `IA_CMD` | ro / rw / rw / rw |

几个关键复位值：

| 寄存器 | 复位值 | 依据 |
|--------|--------|------|
| `COREKIT_REL` | **`0x0000_200A`**（`EXT_ENUM=0` GA、`EXT_VER=0`、`REL_NUM=0x200A` = coreKit “2.00a”） | §3.44.2.8 |
| `SMODE` | `0x28`（`MAX_REJECTS=10`） | §3.44.2.3 |
| `FEATURES` | `0`（手册复位值；本模型固定报 0） | §3.44.2.9 |
| 其余 | `0` | §3.44.2 |

### 命令（`CTRL.CMD[3:0]`，§3.44.2.1）

| 值 | 命令 | 一句话作用 |
|----|------|-----------|
| `0x0` | `NOP` | 空操作 |
| `0x1` | `GEN_NOISE` | 从噪声源产生 384 位 full-entropy seed |
| `0x2` | `GEN_NONCE` | 用 host 写的 nonce 产生 seed（需 `SMODE.NONCE=1`） |
| `0x3` | `CREATE_STATE` | 用待用 seed 实例化 DRBG |
| `0x4` | `RENEW_STATE` | 用待用 seed 重播种 |
| `0x5` | `REFRESH_ADDIN` | 装载 additional input |
| `0x6` | `GEN_RANDOM` | 产生 128 位随机数到 `RAND0..3` |
| `0x7` | `ADVANCE_STATE` | 推进 DRBG 状态（无输出） |
| `0x8` | `RUN_KAT` | 跑已知答案测试 |
| `0xF` | `ZEROIZE` | 清零全部密钥材料 |
| `0x9`–`0xE` | 保留 | 按非法序列处理 |

写 `CTRL` 发起命令，读 `CTRL` 返回状态（手册明确“回读值不保证等于写入值”）。

### DRBG 状态机

模型除了寄存器，只保留两个隐藏字段：`phase`（下面的五个状态）与 `seed_src`
（待用 seed 来自噪声源还是 host nonce）。**每个转换对应一个同名函数**，写法与
`hw/watchdog/linkedsemi_wdt.c` 的相位机一致。`DRBG_STATE` 是 `STAT` 里的可见镜像，
只在 S2/S3 有意义。

```mermaid
stateDiagram-v2
    direction TB

    [*] --> S0 : SYS_RST

    S0: S0 未初始化, 无 seed
    S1: S1 未初始化, 有 seed
    S2: S2 已初始化, 无 seed
    S3: S3 已初始化, 有 seed
    S4: S4 告警, 已自动 zeroize

    S0 --> S1 : GEN_SEED
    S1 --> S1 : GEN_SEED / NOP / RUN_KAT
    S2 --> S3 : GEN_SEED
    S3 --> S3 : GEN_SEED / ADVANCE / REFRESH_ADDIN / NOP / RUN_KAT

    S1 --> S2 : CREATE_STATE
    S3 --> S2 : CREATE_STATE / RENEW_STATE

    S2 --> S2 : GEN_RANDOM / ADVANCE / REFRESH_ADDIN / NOP / RUN_KAT
    S3 --> S2 : GEN_RANDOM

    S0 --> S0 : NOP / RUN_KAT
    S0 --> S0 : ZEROIZE
    S1 --> S0 : ZEROIZE
    S2 --> S0 : ZEROIZE
    S3 --> S0 : ZEROIZE
    S4 --> S0 : ZEROIZE

    S0 --> S4 : ILLEGAL
    S1 --> S4 : ILLEGAL
    S2 --> S4 : ILLEGAL
    S3 --> S4 : ILLEGAL
    S4 --> S4 : ILLEGAL
```

图中 `GEN_SEED` 是 `GEN_NOISE` 与 `GEN_NONCE` 的合称：两者对相位的作用相同，
区别只在 seed 来源（`GEN_NONCE` 还需要 `SMODE.NONCE=1`）。

#### 状态定义

| 状态 | 含义 | `phase` | `STAT.DRBG_STATE` | `seed_src` |
|------|------|---------|-------------------|------------|
| **S0** | 未初始化，无待用 seed（复位后的状态） | `LS_TRNG_PHASE_S0` | 0 | 无效 |
| **S1** | 未初始化，有 seed 待用 | `LS_TRNG_PHASE_S1` | 0 | 1 或 2 |
| **S2** | 已初始化，无待用 seed | `LS_TRNG_PHASE_S2` | 1 或 2 | 保留上次来源 |
| **S3** | 已初始化，有 seed 待用 | `LS_TRNG_PHASE_S3` | 1 或 2 | 1 或 2 |
| **S4** | 告警：出现过非法命令序列，已自动 zeroize | `LS_TRNG_PHASE_S4` | 0 | 无效 |

#### 事件与条件

| 事件 | 触发条件 | 状态迁移 | 模型实现 |
|------|----------|----------|----------|
| `SYS_RST` | 设备复位 | 任意 → S0 | `linkedsemi_trng_reset()` |
| `NOP` | `CMD=0x0`，任意状态 | 自环 | `linkedsemi_trng_nop()`，置 `DONE` |
| `GEN_SEED` | `CMD=0x1`；或 `CMD=0x2` 且 `SMODE.NONCE=1` | S0→S1、S2→S3；S1/S3 自环（换 seed） | `_gen_noise()` / `_gen_nonce()` → `_make_seed()` |
| `CREATE_STATE` | `CMD=0x3` 且 phase ∈ {S1, S3} | S1/S3 → S2 | `_create_state()`：`DRBG_STATE = seed_src`，清 `SEED` |
| `RENEW_STATE` | `CMD=0x4` 且 phase = S3 | S3 → S2 | `_renew_state()`：清 `SEED`，`DRBG_STATE` 不变 |
| `REFRESH_ADDIN` | `CMD=0x5` 且已初始化 | 自环 | `_refresh_addin()` |
| `GEN_RANDOM` | `CMD=0x6` 且已初始化 | S2 自环；S3 → S2 | `_gen_random()`：填 128 位；S3 时清 `SEED` |
| `ADVANCE_STATE` | `CMD=0x7` 且已初始化 | 自环 | `_advance_state()` |
| `RUN_KAT` | `CMD=0x8`，任意状态 | 自环 | `_run_kat()`：置 `KAT_COMPLETED`，不跑真 KAT |
| `ZEROIZE` | `CMD=0xF`，任意状态 | 任意 → S0 | `_zeroize()` |
| `ILLEGAL` | 命令在当前 phase 非法：保留编码 `0x9`–`0xE`、`GEN_NONCE` 而 `NONCE=0`、S4 下的非 `ZEROIZE`/`NOP` 命令 | 任意 → S4 | `_illegal()`：`ILLEGAL_CMD_SEQ=1` + `ISTAT.ALARMS` + 自动 zeroize |

#### 每条命令对寄存器的影响

| 命令 | `ISTAT` 置位 | `DRBG_STATE` | `SEED0..11` | `RAND0..3` | `NPA_DATA` |
|------|--------------|--------------|-------------|------------|------------|
| `NOP` | `DONE` | — | — | — | — |
| `GEN_NOISE` | `DONE`（test mode 另置 `NOISE_RDY`） | — | test mode 写入 seed | — | — |
| `GEN_NONCE` | `DONE` | — | 保持（host 写的 nonce） | — | — |
| `CREATE_STATE` | `DONE` | = `seed_src` | 清 0 | — | — |
| `RENEW_STATE` | `DONE` | 不变 | 清 0 | — | — |
| `REFRESH_ADDIN` | `DONE` | 不变 | — | — | — |
| `GEN_RANDOM` | `DONE` | 不变 | 仅 S3 时清 0 | 128 位新值 | — |
| `ADVANCE_STATE` | `DONE` | 不变 | — | — | — |
| `RUN_KAT` | `KAT_COMPLETED` | 不变 | — | — | — |
| `ZEROIZE` | `ZEROIZED` | 0 | 清 0 | 清 0 | 清 0 |
| `ILLEGAL` | `ALARMS` | 0 | 清 0 | 清 0 | 清 0 |

`DONE` 覆盖“除 `RUN_KAT` 与 `ZEROIZE` 之外”的所有命令，后两者各有独立完成位
（§3.44.2.6）。

### 数据通路：entropy / nonce / PS / addin 是四件事

| 术语 | 何时提供 | 提供者 | 提供什么 | 手册落点 |
|------|----------|--------|----------|----------|
| **entropy** | instantiate / reseed | 噪声源 | 真正的随机性 | `GEN_NOISE` → 条件化模块 → seed |
| **nonce** | instantiate | host | 一次性区分值，保证同一熵下不同实例不同 | `GEN_NONCE` + `SMODE.NONCE`（`STAT.NONCE_MODE` 决定是否允许 `CMD=2`） |
| **personalization string（PS）** | instantiate | host / 固定 | 绑定应用上下文（“我是谁”） | `FEATURES.PS_PRESENT`：为 1 时 `NPA_DATA0..15` 在 `CREATE_STATE` 里当 PS（§3.44.2.9） |
| **additional input（addin）** | **每次 generate** | host | 绑定单次请求上下文（“这次是谁在要”），**不增加熵** | `MODE.ADDIN_PRESENT` + `CMD=5 REFRESH_ADDIN` |

**seed 是一次性原料**：`CREATE_STATE` / `RENEW_STATE` 把它混进 DRBG 内部状态
（AES-CTR 的 Key/V）后即作废，注册表里的 `SEED0..11` 同时清零。手册对这几个字段
都写着“Write value may not match readback due to system state dependency”，正是这个
意思。若允许同一 seed 重复实例化，两次会得到相同的 DRBG 状态，输出流可互相抵消。

### 模型实现（`hw/misc/linkedsemi_trng.c`）

- **命令异步完成**：写 `CTRL` 只记录 `LAST_CMD` 并拉高 `STAT.BUSY`，由
  `QEMUTimer`（`LINKEDSEMI_TRNG_CMD_DELAY_NS`，当前 1 ms）在执行体里完成工作、
  落 `BUSY` 并置对应 `ISTAT` 位。驱动既轮询 `STAT.BUSY` 又等 `ISTAT.DONE`，两条
  路径都被覆盖。
- **熵源**：`qemu_guest_getrandom_nofail()`（与 `nrf51_rng` / `xlnx-versal-trng` 一致），
  受 QEMU 的 `-seed` 影响，qtest 可复现。
- **中断**：一根 IRQ 142；`IE.GLBL[31]` 是总开关，五个源位各自使能，
  `ISTAT` 与 `IE` 共用同一组位位置（`QEMU_BUILD_BUG_ON` 已在编译期钉住）。
- **test / mission 模式**：`SMODE.SECURE_EN=0`（复位值）为 test mode，此时
  `GEN_NOISE` 会把 seed 暴露到 `SEED0..11` 并置 `NOISE_RDY`；mission mode 下两者都不做。
- **`ALARMS`**：按 W1C 实现。
- **迁移**：`phase`/`seed_src` 一并迁移；`post_load()` 若发现 `busy` 会在目标端重新
  排程该命令，并重算中断线。

### 未建模

| 项 | 说明 |
|----|------|
| AES-CTR DRBG 内部状态 | Key/V/reseed 计数不做；`GEN_RANDOM` 直接取 16 字节 host 熵 |
| 条件化函数（DF）与 7 类统计测试 | 无消费者；`ALARMS.FAILED_TEST_ID` 因此恒为 0 |
| `RUN_KAT` 的真测试 | 只置 `KAT_COMPLETED`，不做 KAT，也没有失败注入属性 |
| `SEED0..11` / `NPA_DATA0..15` 的内容语义 | 纯存储（`GEN_NOISE` 在 test mode 会写 seed） |
| `IA_*` 间接访问 | 只存储；`IA_RDATA` 恒 0，`GO` 不触发任何内部访问 |
| 2^19 bit 单次请求上限 | 由驱动自己用 `ADVANCE_STATE` 控制，模型不强制 |
| 时钟 / 复位 | 驱动对 `clocks`/`resets` **都是 optional**，模型不需要 fixed-clock |

### 待确认

| # | 问题 | 当前处理 |
|---|------|----------|
| 1 | S4 的出口：除 `ZEROIZE` 与设备复位外，是否还应在 `ISTAT.ALARMS` 被 W1C 后回 S0？ | 不回；S4 只被 `ZEROIZE`/复位离开 |
| 2 | `RUN_KAT` 置 `KAT_COMPLETED` 还是 `DONE`？ | `KAT_COMPLETED`（§3.44.2.6 的分工）；不跑真 KAT |
| 3 | `GEN_NONCE` 在 `SMODE.NONCE=0` 时判非法（进 S4）是否符合预期？ | 是，依据 `STAT.NONCE_MODE` 的“allows CTRL.CMD value of 2” |
| 4 | 告警自动 zeroize 是否应同时置 `ISTAT.ZEROIZED`？ | 不置；`ZEROIZED` 只属于 `CMD=0xF` |
| 5 | `SEED0..11` 在 seed 被消耗时清零是否正确？ | 清零，对应“readback 可能变”的描述 |
| 6 | `BUSY` 期间再写 `CTRL` 的行为 | 忽略 + `LOG_GUEST_ERROR`，不判非法（驱动总是先轮询 `BUSY`） |
| 7 | `MODE.PRED_RESIST` / `ADDIN_PRESENT` 是否应参与合法性判定？ | 目前只存储，不参与（按当前行为定义） |
| 8 | `ALARMS` 的写语义 | 按 W1C 实现（手册标 rw 且注明“write value may not match readback”） |

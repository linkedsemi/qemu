## CALC_OTBN（`hw/misc/linkedsemi_otbn.c`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

> **状态**：**已实现并接入** —— 模型、机器接线（`0x0110_0000` / IRQ 138 / FDT 节点）、
> `CONFIG_LINKEDSEMI_OTBN` 与 11 例 qtest 就绪。**OTBN 指令集不执行**。
>
> | 项 | 值 |
> |----|----|
> | 窗口 | `otbn` = `0x0110_0000`–`0x0110_FFFF`（**64 KiB**，AHB `CPU0_SYS`；邻居 `sha256@1110000`、`nist_trng@1112000` 在窗口之外） |
> | 内部布局 | CSR `0x0000`–`0x3FFF`；**IMEM `0x4000`（8 KiB）**；**DMEM `0x8000`（3 KiB）** |
> | 中断 | `cpu_otbn_intr` = **138**（完成）；`cpu_otbn_sysc_intr` = **175**（熵握手，**未建模**） |
> | FDT | `/soc/crypto@1100000`，`compatible = "linkedsemi,otbn"`，`interrupt-names = "otbn"`，`linkedsemi,sysc-base = <0x0130_0000>`（取自 `linkedsemi_c_memmap[LINKEDSEMI_C_CPU0_SYSCON]`） |
> | 规模 | **11 个 CSR + 2 个内存窗口**，47 字段 |

### 寄存器映射（§3.52.2.1–2.11）

| 偏移 | 名称 | 访问 | 模型语义 |
|------|------|------|----------|
| `0x000` | `INTR_STATE` | `done[0]` **W1C** | 完成位；写 1 清 |
| `0x004` | `INTR_ENABLE` | `done[0]` RW | 中断使能 |
| `0x008` | `INTR_TEST` | `done[0]` **WO** | 写 1 强制 `INTR_STATE.done=1` |
| `0x00C` | `ALERT_TEST` | `recov[1]`/`fatal[0]` WO | 接受但忽略（无告警通道） |
| `0x010` | `CMD` | `CMD[7:0]` **WO** | 命令，读回 0 |
| `0x014` | `CTRL` | `software_errs_fatal[0]` RW | **非 idle 时写被忽略** |
| `0x018` | `STATUS` | `[7:0]` RO | **0 = idle**（驱动以此判定）；复位值 **`0x04`**，`reset-wipe-us`（默认 1 ms）后自动转 0 |
| `0x01C` | `ERR_BITS` | 17 位 RW | **写任意值清零**（不是 W1C） |
| `0x020` | `FATAL_ALERT_CAUSE` | `[7:0]` RO | 8 个 fatal 错误镜像 |
| `0x024` | `INSN_CNT` | 32b RW | **写任意值清零** |
| `0x028` | `LOAD_CHECKSUM` | 32b RW | 普通读写（真机随窗口写更新，未建模） |

### `CMD` 与 `STATUS` 编码

手册只写 "command" 与复位值 `0x04`，编码取自 OpenTitan `otbn.hjson`：

| `CMD` | 名称 | | `STATUS` | 名称 |
|---|---|---|---|---|
| `0xd8` | `EXECUTE` | | `0x00` | `IDLE` |
| `0xc3` | `SEC_WIPE_DMEM` | | `0x01` | `BUSY_EXECUTE` |
| `0x1e` | `SEC_WIPE_IMEM` | | `0x02` | `BUSY_SEC_WIPE_DMEM` |
| `0xa6` | `RESUME`（`PAUSED` 才生效） | | `0x03` | `BUSY_SEC_WIPE_IMEM` |
| 其它 | 忽略 | | `0x04` | `BUSY_SEC_WIPE_INT`（手册的复位值，模型复位后默认保持 1 ms） |
| | | | `0x05` | `PAUSED`（`WFI`） |
| | | | `0xff` | `LOCKED`（fatal 后需复位） |

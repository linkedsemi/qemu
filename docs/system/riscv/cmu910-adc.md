## ADC 控制器（`linkedsemi-adc`）

> 所属机型：[CMU910PIX / `linkedsemi_c`](cmu910.md)。

CMU910PIX 集成三路相同的 12 位逐次逼近 ADC，寄存器接口对应
`CMU910PIX User Manual V0.6` 第 3.25 章（CMU610 手册第 3.16 章内容基本相同，
只有 `misc` 位域不同，见文末）。每个实例是 ADCv2 寄存器块：

| 实例 | 地址 | 窗口 | PLIC IRQ | 设备树 compatible |
|------|------|------|----------|-------------------|
| `adc0` | `0x6050_B000` | `0x100` | 141 | `linkedsemi,ls2010-adc12b` |
| `adc1` | `0x6050_C000` | `0x100` | 168 | `linkedsemi,ls2010-adc12b` |
| `adc2` | `0x6050_D000` | `0x100` | 182 | `linkedsemi,ls2010-adc12b` |

中断号取自 UM V0.5 “System Interrupt” 表的 **c908 intr No.** 列。该表同时列出
e906 编号（ADC0/1/2 = 155/182/196）；本机是 C908，且 UART12、I2C0、RTC 等
既有设备的 QEMU 常量也都使用 c908 列。厂商 `ls2010-common.dtsi` 的 ADC 节点
误用了 e906 列（`interrupts = <155 4>` 等），与同文件其他外设不一致，因此
QEMU 生成 FDT 时使用手册的 c908 编号。若客户机强行传入厂商 DTB，ADC 中断
会落在错误源上，需要把 DTB 里的 ADC `interrupts` 改成 141/168/182。

QEMU 侧实现为 `hw/adc/linkedsemi_adc.c`，QOM 类型 `linkedsemi-adc`，每个实例
独立映射。

### 1. 建模范围

**已建模**

- `0x000`–`0x0C8` 的完整寄存器块（51 个 32 位寄存器）；
- 三种转换模式：regular、injection、LOOP/FIFO；
- 转换结束/错误中断的 `raw / mask / stat / clear` 通路和电平中断线；
- 模拟看门狗（AWD）高/低阈值比较；
- FIFO 清空、填充级别、溢出；
- 每个通道的输入采样值（QOM 属性，见 §5）；
- 软件可编程的 `adc_res` 缩放和 `data_align` 对齐。

**未建模（寄存器可读写，但只作为存储）**

- 模拟电气特性、参考电压、输入缓冲/AMIC/DAC 测试路径；
- ADC 时钟分频、采样时间、`smpl_dly`/`trig_dly`/`fif_intv` 等时序；
- BLE MAC 的 RSSI 捕获请求（`rsi_ctrl`）；
- DMA 请求（`misc_ctrl.dma_en/dma_rgl_en/dma_inj_en`）；
- `adc_scan`/`auto_inj` 的硬件自动扫描；
- 校准/trim（`adch`、`adr`）。

这些寄存器按手册位域保存，读回写入值；没有对应的外部事件源。

### 2. 寄存器映射

`Res` 位读 0、写忽略。未列出的访问（`0x0CC`–`0x0FF`）读 0、写忽略。

| 偏移 | 名称 | 访问 | 复位值 | 位域 |
|------|------|------|--------|------|
| `0x000` | `adch` | RW | `0x8000_0000` | `os_calv[31:24]`、`ge_calv[23:16]`、`trim_en[8]` |
| `0x004` | `adr` | RW | `0x0090_A1C0` | `hs[23]`、`en_inbuf_a[22]`、`en_inbuf_b[21]`、`vref_trim[20:16]`、`vrefbuf_en[15]`、`vref_bp[14]`、`msb_cal[13:12]`、`g_cal[11]`、`lp_ctl[10]`、`os_cal[9]`、`vcm_en[8]`、`vref_en[7]`、`vrsel[6:4]`、`test[3]`、`dac_testen[2:1]`、`amic_testen[0]` |
| `0x008` | `amic_ctrl` | RW | `0x0000_023E` | `tsten[15]`、`en[14]`、`mute_inpga[13]`、`mbvsel[12]`、`lv_en[11]`、`inmute[10]`、`pga_vol[9:4]`、`vmidsel[3:2]`、`ibsel[1:0]` |
| `0x00C` | `misc` | RW | 0 | `smpl_dly[31:20]`、`trig_dly[19:12]`、`adc_conv_off[8]`、`inj_term_en[4]`、`fif_smphld[2]`、`inj_smphld[1]`、`reg_smphld[0]` |
| `0x010` | `tsmp` | RW | 0 | `tsmp_ch15..0`，每个通道 2 bit |
| `0x014` | `awd` | RW | 0 | `reg_awden[12]`、`inj_awden[8]`、`awd_single[4]`、`awd_channel[3:0]` |
| `0x018` | `awd_h` | RW | `0x0000_0FFF` | `awd_hvl[11:0]` |
| `0x01C` | `awd_l` | RW | 0 | `awd_lvl[11:0]` |
| `0x020`–`0x02C` | `inj_off00..03` | RW | 0 | `inj_offset0..3[11:0]` |
| `0x030` | `fif_ctrl0` | RW/WO | 0 | `fifo_clr[20]`（WO，写 1 清 FIFO）、`fif_seqlen[17:16]`、`fif_seq03..00[15:0]` |
| `0x034` | `reg_ctrl0` | RW | 0 | `reg_seq07..00`，每个 4 bit |
| `0x038` | `reg_ctrl1` | RW | 0 | `reg_seq15..08`，每个 4 bit |
| `0x03C` | `inj_ctrl` | RW | 0 | `reg_seqlen[23:20]`、`inj_seqlen[17:16]`、`inj_seq03..00[15:0]` |
| `0x040` | `rsi_ctrl` | RW | 0 | `rsi_ch[7:4]`、`rsi_en[0]` |
| `0x044` | `fif_ctrl1` | RW | 0 | `fif_intv[15:0]` |
| `0x048` | `disc_ctrl` | RW | 0 | `disc_num[11:8]`、`inj_discen[4]`、`reg_discen[0]` |
| `0x04C` | `misc_ctrl` | RW | `0x30` | `adc_div[24:16]`、`dma_inj_en[14]`、`dma_rgl_en[13]`、`dma_en[12]`、`data_align[8]`、`adc_res[5:4]`（复位 3）、`adc_scan[2]`、`auto_inj[1]`、`adc_en[0]` |
| `0x050` | `trig` | W1C | 0 | `fif_trig[8]`、`inj_trig[4]`、`reg_trig[0]`；触发位读回恒 0 |
| `0x054` | `clk_cfg` | RW | 0 | 16 个通道各 2 bit |
| `0x058` | `byp_cfg` | RW | 0 | `res_byp_cfg15..0[31:16]`、`buf_byp_cfg15..0[15:0]` |
| `0x05C` | `ch_cfg` | RW | 0 | `adc_ch_cfg15..0[31:16]`（group B 指示）、`adc_ch_en15..0[15:0]` |
| `0x060` | `intr_msk` | RW | 0 | `intr_msk[8:0]`，1 = 输出到 CPU |
| `0x064` | `intr_clr` | WO | 0 | `intr_clr[8:0]`，写 1 清 `intr_raw` 对应位 |
| `0x068` | `intr_stat` | RO | 0 | `intr_stat[8:0] = intr_raw & intr_msk` |
| `0x06C` | `intr_raw` | RO | 0 | `intr_raw[8:0]` |
| `0x070`–`0x0AC` | `reg_dat00..15` | RO | 0 | 每 rank 16 bit 转换结果 |
| `0x0B0`–`0x0BC` | `inj_dat00..03` | RO | 0 | 每 rank 16 bit 注入转换结果 |
| `0x0C0` | `fif_dat` | RO | 0 | `fif_dat[15:0]`，读一次弹出一个 FIFO 项 |
| `0x0C4` | `fifo_flvl` | RO | 0 | `fifo_flvl[3:0]` 当前 FIFO 项数 |
| `0x0C8` | `stat` | RO | 0 | `cnvt_req[7:4]`、`fsm[2:0]`；模型空闲时恒 0 |

中断位定义：

| 位 | 名称 | 置位条件 |
|----|------|----------|
| 0 | `awdl` | AWD 低阈值告警 |
| 1 | `awdh` | AWD 高阈值告警 |
| 2 | `reg_end` | regular 序列完成 |
| 3 | `inj_end` | injection 序列完成 |
| 4 | `fif_end` | LOOP 序列完成 |
| 5 | `fif_ovr` | FIFO 溢出 |
| 6 | `reg_err` | regular 触发重叠 |
| 7 | `inj_err` | injection 触发重叠 |
| 8 | `fif_err` | LOOP 触发重叠 |

### 3. 行为说明

- **触发**：向 `trig.reg_trig/inj_trig/fif_trig` 写 1 启动对应模式；触发位
  立即自清，读回恒 0。`misc_ctrl.adc_en = 0` 时触发被丢弃并记 guest error。
- **转换是即时的**：模型在触发写操作内完成整段序列并置结束标志（`reg_end`/
  `inj_end`/`fif_end`），然后返回。QEMU 不模拟 ADC_CLK、采样时间或
  `smpl_dly`/`trig_dly`，所以驱动轮询 `intr_raw` 或等待中断都会立即看到结果。
- **序列长度**：`reg_seqlen`、`inj_seqlen`、`fif_seqlen` 都是“长度 − 1”，
  与 Zephyr 驱动 `adc_ls.c` 的写法一致。模型分别上限为 16/4/4。
- **regular**：从 `inj_ctrl.reg_seqlen` 取长度，从 `reg_ctrl0/1` 的
  `reg_seq00..15` 取通道；结果依次写入 `reg_dat00..15`。序列中的每个通道都
  参与 AWD（若 `awd.reg_awden = 1`）。
- **injection**：从 `inj_ctrl.inj_seqlen` 取长度，从 `inj_seq00..03` 取通道；
  结果 = `(sample + inj_offN) & 0xffff`，写入 `inj_dat00..03`。AWD 由
  `awd.inj_awden` 使能。
- **LOOP/FIFO**：从 `fif_ctrl0.fif_seqlen` 取长度，从 `fif_seq00..03` 取通道；
  结果依次压入 FIFO，`fifo_flvl` 反映项数，置 `fif_end`。写
  `fif_ctrl0.fifo_clr = 1` 清空 FIFO；`fif_dat` 读操作弹出最早一项。
- **FIFO 深度**：手册没有给出深度，模型取 **8 项**（大于单次序列上限 4）。
  已满时新数据被丢弃并置 `fif_ovr`，`fif_end` 仍置位表示序列结束。
- **AWD**：对 12 位原始采样值比较；`raw > awd_h` 置 `awdh`，`raw < awd_l`
  置 `awdl`。`awd_single = 1` 时只比较 `awd_channel`，否则比较所有转换通道。
  AWD 只作用于 regular/injection，不作用于 LOOP 模式。
- **数据格式**：先取 12 位采样值，injection 加上 offset，按
  `misc_ctrl.adc_res` 乘 64/16/4/1（00/01/10/11），结果截断为 16 位；
  `misc_ctrl.data_align = 1` 时再左移 4 位（12 位数据对齐到 2 字节的 MSB）。
  AWD 始终比较未缩放、未对齐的 12 位值。
- **`misc_ctrl` 是整体写寄存器**：`adc_res` 复位值为 3（×1），只写
  `adc_en = 1` 会把 `adc_res` 写成 0（×64）。驱动应显式写入 `adc_res = 3`
  或采用读-改-写；Zephyr `adc_ls.c` 初始化时写 `ADC_ADC_RES_MASK`，正是这个
  原因。
- **中断**：`intr_raw` 由事件置位；`intr_stat = intr_raw & intr_msk`；
  `intr_stat != 0` 时拉高 PLIC 中断线。写 `intr_clr` 的 1 位清除对应
  `intr_raw` 位。`intr_clr` 本身读回 0。
- **`stat`**：模型不维护可见的 FSM/转换请求状态，恒读 0。
- **重叠触发**：由于转换即时完成，`reg_err`/`inj_err`/`fif_err` 不会置位；
  保留位定义以便迁移/未来扩展。

### 4. 复位

设备复位只清寄存器、FIFO 和中断线，**不清除** QOM 通道采样值（它们代表
外部模拟输入）。复位值见 §2 表。

### 5. 输入采样值

QEMU 没有模拟引脚，采样值由 16 个 QOM 属性提供：

| 属性 | 类型 | 默认值 | 含义 |
|------|------|--------|------|
| `channel0` … `channel15` | uint32 | `0x800` | 通道 0–15 的 12 位采样值；只使用低 12 位 |

默认 `0x800` 表示未接输入时的中点电平。测试或用户可以用 `-global` 覆盖：

```bash
qemu-system-riscv64 -M linkedsemi_c ... \
    -global linkedsemi-adc.channel0=0x123 \
    -global linkedsemi-adc.channel1=0x456
```

这些属性对所有 `linkedsemi-adc` 实例生效（三个 ADC 共用同一组模拟输入模型）。

### 6. 机器集成

- `include/hw/riscv/linkedsemi_c.h`：增加 `LINKEDSEMI_C_ADC0/1/2` memmap 索引；
- `hw/riscv/linkedsemi_c.c`：增加中断号 141/168/182、memmap 项、FDT 节点，
  删除原来 `ls2010.adc0/1/2` 的 unimplemented 桩；
- FDT 节点属性：`compatible = "linkedsemi,ls2010-adc12b"`、`reg`、`interrupts
  = <IRQ 4>`、`#io-channel-cells = <1>`、`linkedsemi,vref-mv = <2500>`、
  `linkedsemi,adc-clk-div = <36>`、`status = "okay"`；
- 厂商 DTS 里的 `linkedsemi,ana-syscon` 引用不生成：该 syscon 在 QEMU 中仍是
  unimplemented 桩，ADC 模型不依赖它。

### 7. 测试

设备级 qtest：`tests/qtest/linkedsemi-adc-test.c`。

| 用例 | 覆盖点 |
|------|--------|
| `reset-values` | §2 表中所有复位值 |
| `register-masks` | 保留位读 0、RO 寄存器写忽略、`intr_clr`/`fifo_clr` 自清 |
| `regular-scan` | 多 rank regular 序列、通道选择、`reg_dat` 数值、`reg_end` |
| `injection` | 注入序列、`inj_off` 加偏移、`inj_end` |
| `loop-fifo` | FIFO 填充、`fifo_flvl`、`fif_dat` 弹出顺序、`fifo_clr`、溢出 |
| `irq-mask` | `intr_stat = raw & msk`、PLIC 141/168/182 中断线、`intr_clr` 清除 |
| `awd` | 高/低阈值、`awd_single`、regular/injection 使能门控 |
| `format` | `adc_res` 缩放、`data_align` 左对齐、`adc_en = 0` 时触发被忽略 |
| `instances` | 三个实例寄存器空间和中断相互独立 |

机器 qtest `linkedsemi-machine-test.c` 增加三个 ADC FDT 节点的
compatible/reg/interrupts 检查。

### 8. 与 CMU610 的差异

CMU910 与 CMU610 的 ADC 寄存器块相同，唯一实质差异是 `misc (0x00C)`：

| 字段 | CMU610 | CMU910 |
|------|--------|--------|
| `smpl_dly` | `[27:16]` | `[31:20]` |
| `trig_dly` | `[13:12]` | `[19:12]` |

本模型按 CMU910（UM V0.6）实现。CMU910 的 `smpl_dly` 和 `trig_dly` 都只做
存储，不参与转换时序，所以这一差异不影响可见行为；寄存器读写掩码按上表。

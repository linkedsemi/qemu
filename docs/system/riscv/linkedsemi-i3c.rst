Linkedsemi I3C SDR-only controller
==================================

The ``linkedsemi_c`` machine models the SoC's I3C SDR-only controller at
``0x0130_4000`` (4 KiB) with PLIC source 37.  The model is implemented in
``hw/i3c/linkedsemi_i3c.c`` and reuses the I3C bus/target abstractions from
``hw/i3c/core.c``; it is not a copy of the Aspeed DW-I3C model.

Sources of truth
----------------

- Register workbook: ``i3c all_910.xlsx`` (43 registers).
- Zephyr driver: ``zephyr/drivers/i3c/i3c_linkedsemi.c`` and its
  ``ls_i3c/reg_i3c.h`` field definitions.
- QEMU I3C bus API: ``hw/i3c/core.c`` / ``include/hw/i3c/i3c.h``.

Composition
-----------

.. list-table::
   :header-rows: 1
   :widths: 34 46 20

   * - File
     - Role
     - QOM type
   * - ``hw/i3c/linkedsemi_i3c.c``
     - Register file, FIFOs, controller state machine, interrupts, ENTDAA
     - ``linkedsemi-i3c``
   * - ``hw/i3c/core.c``
     - I3C bus, target base class, CCC/ENTDAA/IBI flow, legacy I2C bridge
     - ``i3c-bus``, ``i3c-target``
   * - ``hw/i3c/mock-i3c-target.c``
     - Test target used by the qtests
     - ``mock-i3c-target``

The controller creates an I3C bus named ``i3c.<device-id>`` and a legacy I2C
sub-bus named ``i3c.<device-id>-legacy-i2c``, matching the naming of the I2C
controller buses.  Targets are attached with ``-device <type>,bus=i3c.0``.
The ``device_id`` argument of ``linkedsemi_i3c_create()`` is stored in the
device before realize, so a machine with several controllers gets unique bus
and legacy sub-bus names (``0``, ``1``, ...).

The bus is the Linkedsemi-specific ``linkedsemi-i3c-bus`` type (a
``TYPE_I3C_BUS`` subclass).  IBI callbacks are installed on that subclass and
use a controller pointer stored in the bus, so multiple Linkedsemi instances
and mixed controller models cannot overwrite each other's IBI handlers.
External buses passed through the ``i3c-bus`` property must be created with
``linkedsemi_i3c_bus_create()``.

Machine integration
-------------------

- MMIO: ``0x0130_4000``, 4 KiB.
- IRQ: PLIC source 37.
- FDT: ``/soc/i3c@1304000``, compatible ``linkedsemi,i3c``,
  ``clock-frequency = <50000000>``, ``i3c-scl-hz = <1000000>``,
  ``i2c-scl-hz = <400000>``, ``#address-cells = <3>``, ``#size-cells = <0>``.
- ``RISCV_LINKEDSEMI_C`` selects ``LINKEDSEMI_I3C`` and ``I3C_DEVICES`` so the
  controller and the user-pluggable mock target are built.

Register map
------------

The model implements the controller register subset.  Target-only registers
are not modelled: reads return zero and writes are ignored.  Setting
``SCONFIG.SLVENA`` logs ``LOG_UNIMP`` and leaves the device in controller
mode.

.. list-table::
   :header-rows: 1
   :widths: 10 22 10 14 44

   * - Offset
     - Name
     - Access
     - Reset
     - Function
   * - 0x000
     - CFGR (M_CFG)
     - RW
     - 0
     - Controller enable, FIFO flush/threshold, SMODE, TSFSET trigger
   * - 0x004
     - SCONFIG
     - RW
     - 0x002f0000
     - Role/config register; only the controller role is modelled
   * - 0x020
     - SDMACTRL
     - RW/RO
     - 0x10
     - DMA trigger configuration
   * - 0x02c
     - SDATACTRL
     - RW/RO
     - 0x80000030
     - FIFO counts, empty/full, thresholds, flush
   * - 0x080
     - TIMINGR0
     - RW
     - 0x04080101
     - SCL high/low timing for I2C/I3C
   * - 0x084
     - TIMINGR1
     - RW
     - 0x000f0020
     - Free/AVAL/SDA-hold timing
   * - 0x088
     - TIMINGR2
     - RW
     - 0
     - Controller stall configuration
   * - 0x08c
     - CR (M_CTRL)
     - WO
     - -
     - C-FIFO control word
   * - 0x090
     - SR (M_SR)
     - RO
     - -
     - Status word; S-FIFO read when SMODE=1
   * - 0x094
     - TDR (M_WDATA)
     - WO
     - -
     - Controller TX byte
   * - 0x098
     - RDR (M_RDATA)
     - RO
     - -
     - Controller RX byte
   * - 0x10c
     - CCCMASK
     - RW
     - 0x7f
     - Pass-through mask for unhandled CCCs
   * - 0x110
     - ERRWARNMASK
     - RW
     - 0x0f3f
     - Error contribution mask
   * - 0x140-0x14c
     - M_DEVR1..4
     - RW/RO
     - 0
     - IBI/controller-role policy and target dynamic address
   * - 0x150
     - IER (M_INTR_SET)
     - RW
     - 0
     - EVR interrupt enable
   * - 0x154
     - CEVR (M_INTR_CLR)
     - W1C
     - -
     - Clear latched EVR flags
   * - 0x158
     - EVR (M_INTR_RAW)
     - RO
     - 0x113
     - FIFO/frame/error/IBI flags
   * - 0x15c
     - M_RIBIDATA
     - RO
     - 0
     - Received IBI payload bytes
   * - 0x160
     - M_SER
     - RO
     - 0
     - Controller error status
   * - 0x164
     - M_RMR
     - RO
     - 0
     - Received IBI address and byte count

Target-only registers (``SSTATUS``, ``SCTRL``, ``SINTSET``, ``SINTCLR``,
``SINTMASKED``, ``SERRWARN``, ``SWDATAB``/``SWDATABE``/``SWDATAH``/
``SWDATAHE``, ``SRDATAB``/``SRDATAH``, ``IBIEXTIDATA``/``WIBIDATAB1``,
``SCAPABILITIES``, ``DYNADDR``, ``MAXLIMITS``, ``PARTNO``, ``IDEXT``,
``SVENDORID``, ``STCCLOCK``, ``MSGMAPADDR`` and ``SCONFIG2``) are not
modelled: reads return zero and writes are ignored.

Key fields:

- **CR**: ``MEND[31]``, ``MTYPE[30:27]`` (1 header, 2 private, 3 direct,
  4 legacy I2C, 6 CCC), ``CCC/ADD[23:16]``, ``RNW[16]``, ``DCNT[15:0]``.
- **SR**: ``MID[31:24]``, ``DIR[18]``, ``ABT[17]``, ``XDCNT[15:0]``.
- **EVR/IER/CEVR**: ``CFEF[0]``, ``TXFEF[1]``, ``CFNFF[2]``, ``SFNEF[3]``,
  ``TXFNFF[4]``, ``RXFNEF[5]``, ``CFFF[6]``, ``TXFF[7]``, ``RXEF[8]``,
  ``FCF[9]``, ``RXTGTENDF[10]``, ``ERRF[11]``, ``IBIF[15]``,
  ``CRF[17]``, ``HJF[19]``.
- **SER**: ``ANACK[8]``, ``DNACK[9]``, ``COVR[7]``, ``DOVR[6]``, ``PERR[4]``,
  ``CODERR[3:0]``.
- **SCONFIG**: SADDR[31:25], BAMATCH[23:16], OFFLINE[9], IDRAND[8],
  S0IGNORE[3], MATCHSS[2], NACK[1], SLVENA[0].  SLVENA only produces the
  unsupported-target notice.
- **M_DEVRx**: DIS[31], SUSP[19], IBIDEN[18], CRACK[17], IBIACK[16], DA[7:1].


Zephyr driver mapping
---------------------

.. list-table::
   :header-rows: 1
   :widths: 34 66

   * - Driver flow
     - Register interaction
   * - ``ls_i3c_dev_init`` / ``ls_i3c_init``
     - CFGR (CE3_ENABLE, TX/RX thresholds, EXIT/RST pattern, SMODE,
       MASTER_EN), SCONFIG, IER; SCONFIG2 writes are ignored
   * - ``ls_i3c_cntlr_wave_init``
     - TIMINGR0/1/2
   * - ``ls_i3c_target_config`` (called during init)
     - Writes SMAXLIMITS/SIDEXT/SCONFIG.SADDR/SVENDORID/SIDPARTNO;
       target-only registers are not modelled
   * - ``ls_i3c_transfer``
     - IER (FC/CFNF/SFNE/RXFNE/TXFNF/ERR), CFGR.TSFSET, CR, TDR, RDR,
       EVR, CEVR, SR, SER
   * - ``ls_i3c_event_isr_cf/tx/rx``
     - CR (one control word per message), TDR, RDR
   * - ``ls_i3c_isr``
     - EVR & IER, TDR/RDR, SR, CEVR
   * - ``ls_i3c_do_ccc``
     - CFGR.TSFSET + FIFO flushes, CR (CCC then DIRECT),
       TDR/RDR, EVR, SER
   * - ``ls_i3c_do_daa``
     - CR (broadcast ENTDAA), RDR (8 PID/BCR/DCR bytes),
       TDR (``DA << 1``), EVR, SER

Controller functionality
------------------------

Implemented and qtest-covered:

- Controller enable/reset, timing registers, FIFO flush and thresholds.
- Private SDR write and read, including multi-byte FIFO traffic.
- Direct CCC (GETPID tested; direct write/read uses the same path).
- Broadcast CCC with payload.
- ENTDAA: broadcast ENTDAA, 8-byte PID/BCR/DCR collection per target,
  interactive ``DA << 1`` address write, dynamic address assigned on the
  QEMU I3C bus.
- RESTART/STOP semantics via CR.MEND.
- EVR/IER/CEVR interrupt flags and the PLIC 37 level.
- Error path: address NACK sets SER.ANACK and EVR.ERRF.
- Per-message status words for every completed control word, including CCC and
  DIRECT messages; ``M_SR.MID`` restarts at 0 for each new frame.
- SMODE=1 S-FIFO and SFNEF; SR.XDCNT/MID/DIR.
- Legacy I2C controller transfers over the I3C bus's legacy I2C sub-bus.
- IBI bus callbacks: EVR.IBIF, M_RMR.RADDR, M_RIBIDATA.  The callbacks live on
  the ``linkedsemi-i3c-bus`` subclass and dispatch to the controller stored in
  the bus, so multiple instances and mixed controller models are safe.  The
  mock target's delayed IBI timer is not runnable under qtest stdio in this
  tree.

Not implemented / limited:

- HDR modes: the IP is SDR-only; the model does not implement HDR.
- Target mode: not modelled.  Target-only registers are unimplemented
  (reads return zero, writes are ignored); setting ``SCONFIG.SLVENA`` logs
  ``LOG_UNIMP`` and leaves the device in controller-only mode.  A future
  ``I3CTarget`` adapter would be needed for target support.
- DMA: CFGR/SDMACTRL/SDATACTRL DMA enables and triggers are stored, but no
  external DMA request lines are wired.  The Zephyr driver uses FIFO/PIO.
- Fm+ clock-stretching constraints are inherited from the QEMU I2C bus; only
  Fm was exercised (i2c-ddc).
- CCCMASK/ERRWARNMASK filtering and M_DEVRx IBI policy are stored but not
  used to filter traffic.

Tests
-----

``tests/qtest/linkedsemi-i3c-test.c`` (11 subtests):

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Test
     - Coverage
   * - ``reset``
     - Reset values of the implemented registers
   * - ``register-semantics``
     - CFGR/TSFSET, RW/RO masks, IER/CEVR/EVR/SER, SDATACTRL
   * - ``target-registers-unimplemented``
     - Target-only registers read zero and ignore writes
   * - ``private-transfer``
     - Write "ABCD" and read it back through the mock target
   * - ``ccc-getpid``
     - Broadcast GETPID + direct read; PID bytes
   * - ``entdaa``
     - ENTDAA 8-byte collection, address assignment, later private access
   * - ``entdaa-two-targets``
     - Two mock targets on the bus, sequential address assignment and
       per-address private access
   * - ``irq``
     - EVR.FCF to PLIC 37, CEVR clears
   * - ``i2c-legacy``
     - i2c-ddc EDID read over the legacy sub-bus
   * - ``address-nack``
     - SER.ANACK / EVR.ERRF for an absent target
   * - ``smode-status-fifo``
     - SMODE=1 S-FIFO, SFNEF, SR.XDCNT/MID, CCC status words

Result: 11/11 pass.  The existing linkedsemi qtests (dwmac, DMA, SSI, I2C,
SDHCI, RTC) also pass, as do the Aspeed qtests after the I3C subsystem was
ported.

Zephyr driver verification status
---------------------------------

The Zephyr driver's exact MMIO sequences are replayed by the qtests, but the
driver was **not** run on ``linkedsemi_c`` in this workspace.  The only
Linkedsemi Zephyr board available here (``lsqsh_evb``) targets a different
SoC: SRAM at ``0x1000_0000``, UART at ``0x400a_1000`` and a CLIC interrupt
controller.  ``linkedsemi_c`` uses DRAM at ``0xc000_0000``, the DW APB UART
at ``0x9600_e000``, ``thead,c900-plic`` at ``0x4000_0000_0000`` and
``thead,c900-clint`` at ``0x4004_0000_0000``.  A Zephyr board/DTS for the
QEMU machine is therefore required before the driver can boot.

Minimum DT node for such a board::

    i3c0: i3c@1304000 {
        compatible = "linkedsemi,i3c";
        reg = <0x1304000 0x1000>;
        interrupts = <37 4>;          /* PLIC source, level-high */
        clock-frequency = <50000000>;
        i3c-scl-hz = <1000000>;
        i2c-scl-hz = <400000>;
        bcr = <0x42>;
        status = "okay";
        /* an i3c target child with an assigned-address may be added */
    };

The QEMU side attaches the peer with
``-device mock-i3c-target,bus=i3c.0,static-address=0x32,...``.

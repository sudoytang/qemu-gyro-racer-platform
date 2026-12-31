# Nexys 4 DDR Gyro Racer hardware map

## Sources and scope

* [Hardware](https://github.com/sudoytang/ece532_gyro_racer/tree/a3e00dc7222db076a869f5c39e03a392bf8ef45d/final/gyro_racer_proj/gyro_racer.srcs/sources_1)
  (H). Paths below are relative to this sources_1 directory. Use
  `bd/design_1/design_1.bd` (BD) and follow each component's xci_name
  to `bd/design_1/ip/<xci_name>/<xci_name>.xci` for MODELPARAM_VALUE.
  The project file gyro_racer.xpr selects the imported RTL.
* [Game](https://github.com/sudoytang/ece532_game_logic/tree/4aba71f2560497d546d63ce49ae0b4fa0bfaad24)
  (G). Driver filenames below are under `platform/microblaze/` unless qualified.
  BSP names omit the common XPAR_ prefix. Device IDs index BSP tables.
  A recovered SDK header confirms both VDMA IDs and all five interrupts.
  It lacks audio DMA, so derive that block from the final BD and XCI.

## CPU data space

BD path `design.addressing["/microblaze_0"].address_spaces.Data.segments`.
Ends are inclusive. Each 64 KiB window is a decode aperture, not a promise
of 64 KiB of implemented registers. Other masters can map the same RAM.

| BD instance | Start | End | Game consumer and BSP symbol |
|---|---|---|---|
| microblaze_0_local_memory | 00000000 | 00003fff | lscript.ld, main.cc vectors, intc.cpp |
| axi_gpio_gyrocon | 40000000 | 4000ffff | gyro.hpp, adma.hpp AXI_GPIO_GYROCON_BASEADDR |
| axi_gpio_ctrl | 40020000 | 4002ffff | button_switch.cpp AXI_GPIO_CTRL_BASEADDR |
| axi_uartlite_0 | 40600000 | 4060ffff | main.cc xil_printf, expected BSP console |
| microblaze_0_axi_intc | 41200000 | 4120ffff | intc.cpp INTC_0_DEVICE_ID |
| axi_timer_0 | 41c00000 | 41c0ffff | timer.hpp TMRCTR_0_DEVICE_ID |
| axi_dma_0 | 41e00000 | 41e0ffff | adma.hpp AXIDMA_0_DEVICE_ID |
| sprite_controller_0 | 44a00000 | 44a0ffff | sprite_engine.hpp SPRITE_CONTROLLER_0_BASEADDR |
| vdma_fg0 | 44a10000 | 44a1ffff | platform/disp_man.hpp, vdma.hpp VDMA_FG0_DEVICE_ID |
| vdma_bg | 44a20000 | 44a2ffff | platform/disp_man.hpp, vdma.hpp VDMA_BG_DEVICE_ID |
| test3_v1_0_0 | 44a30000 | 44a3ffff | gyro.hpp TEST3_V1_0_0_BASEADDR |
| test3_v1_0_1 | 44a40000 | 44a4ffff | gyro.hpp TEST3_V1_0_1_BASEADDR |
| axi_ps2_0 | 44a50000 | 44a5ffff | keyboard.hpp AXI_PS2_0_DEVICE_ID |
| mig_7series_0 | 80000000 | 87ffffff | lscript.ld DDR and memory/memory.cpp |
| axi_bram_ctrl_0 | c0000000 | c0001fff | lscript.ld AXI BRAM |

G lscript.ld reserves the first 0x50 bytes of the 16 KiB local BRAM
(reset 0, software exception 8, interrupt 0x10, hardware exception 0x20).
The remaining length is 0x3fb0. Do not allocate another RAM for the ILMB
alias. The 32 MiB TLSF pool at 0x84000000..0x85ffffff (memory/memory.hpp
and .cpp) lies inside DDR. Check ELF sections and stack against it at link
time. The linker script alone does not prove they cannot collide.

## Interrupt wiring

BD nets connect interrupts_concat/InN to bit N of microblaze_0_intr.
The INTC XCI gives C_NUM_INTR_INPUTS=5, C_KIND_OF_INTR=0xffffffc1,
C_KIND_OF_EDGE and C_KIND_OF_LVL all ones. Only the low five bits apply.

| IRQ | BD source | Trigger | BSP vector or use |
|---|---|---|---|
| 0 | axi_uartlite_0/interrupt | rising | console polling |
| 1 | axi_timer_0/interrupt | high | INTC_0_TMRCTR_0_VEC_ID |
| 2 | axi_ps2_0/PS2_interrupt | high | MICROBLAZE_0_AXI_INTC_AXI_PS2_0_PS2_INTERRUPT_INTR |
| 3 | vdma_bg/mm2s_introut | high | main.cc expects INTC_0_AXIVDMA_0_VEC_ID |
| 4 | vdma_fg0/mm2s_introut | high | main.cc expects INTC_0_AXIVDMA_1_VEC_ID |

The foreground XCI ends in axi_vdma_0_0 and the background in axi_vdma_1_0.
The recovered xparameters.h maps BG to DeviceId 0 and IRQ 3 and FG0 to
DeviceId 1 and IRQ 4, matching registerAllIntrs() and the final BD.
Do not infer IRQ order from addresses or filenames. No sprite or audio IRQ
enters the concat. The hardware supports fast interrupts (C_HAS_FAST=1 and
CPU C_USE_INTERRUPT=2). G intc.cpp uses XIntc_Connect and the ordinary
exception handler. The irq.py and audio-bsp.sh tests cover entry via
0x10 and return from the timer handler.

## Clocks, CPU and reset

* H microblaze_0 XCI and BD microblaze_0_Clk: little-endian MicroBlaze 11.0,
  100 MHz, no MMU, PVR=0, FPU=2, HW_MUL=2, division, barrel shift,
  MSR, PCMP and reorder instructions enabled. Both caches are 32 KiB,
  data write-back, address range 0x80000000..0xffffffff. Cache coverage
  does not create RAM. Preserve guest flush instructions around DMA.
* H clk_wiz_1 outputs clk_sys 100 MHz (CPU, AXI registers, DMA memory
  ports, timer, FIFO and audio), clk_mig 200 MHz (MIG input), clk_vga
  40 MHz (VDMA streams and video timing). The MIG UI runs in a separate
  domain. H v_tc_0 C_GEN_* totals 1056 by 628 with 800 by 600 active
  pixels, about 60.32 Hz. Schedule frame events in virtual time.
* BD rst_clk_wiz_1_100M drives mb_reset, SYS_Rst and active-low
  peripheral_aresetn. The latter resets both gyro systems, AXI peripherals
  and DMA engines. Model reset without assuming DDR contents are cleared.

## Register behavior

Offsets below are hexadecimal byte offsets from each aperture. Use
little-endian words. Reset values for custom registers follow RTL.
For vendor blocks the register list describes the driver-facing subset.
Confirm full reset words, reserved bits, error paths and BSP console routing
against the matching IP revision before implementing them.

### Custom logic and GPIO

* Sprite: H `imports/sprite_controller/ctrl.v` lines 117–128, 223–322,
  397–403 and G sprite_engine.hpp. All six words reset to zero. Write
  +00 bit 0 to start, bit 1 to enable interrupts, bit 2 to acknowledge.
  Start and acknowledge self-clear. At +04 bits 0 and 1 reflect reader
  and writer busy. Bit 2 latches the enabled falling edge of reader busy,
  which takes priority over acknowledge. Byte strobes update +08 tile16,
  +0c tile32, +10 sprite table and +14 destination buffer addresses.
  The game writes pointers and starts with 1. No CPU interrupt is wired.
* Both test3 instances: H `imports/gyro_reader_0325/gyro_reader_v1_0_S00_AXI.v`
  lines 232–285 and 391–395, plus axes.v. Four words reset to zero.
  +00 holds software data. +04/+08/+0c sample X/Y/Z on non-write cycles,
  replacing transient writes. The angle outputs are bits 43:28 of the
  accumulators. G gyro.hpp assigns the +08 Y reading to x. Preserve the
  register order. System reset clears calibration and integration.
  Angle reset clears integration only.
* H BD gpio_ctrl_index1 and index3 route gyrocon +00 bits 1 and 3 to
  angle_reset for players 0 and 1. G pulses a bit then writes zero.
  Bits 0 and 2 are named system resets in G but their slice outputs are
  unconnected. At +08 bits 0/1 report FIFO prog_empty/prog_full
  (audio_fifo_ef). H axis_data_fifo_0 depth 1024, thresholds 200/800.
  The separate ctrl GPIO exposes buttons at +00 (5 bits) and switches
  at +08 (16 bits). Both GPIO XCI output defaults are zero. Input values
  depend on the external signals.
* PS/2: hardware repository `ip_keyboard/axi_ps2_1.0/src/axi_ps2_v1_0_S_AXI.vhd`
  lines 145–152, 244–265, 403–422 and 467–551, plus
  `drivers/axi_ps2_v1_0/src/axi_ps2_l.h` under that IP.
  Write 0xA at +00 to pulse reset. +04 reports status, reading +08
  acknowledges RX, writing +0c triggers TX. Reset clears software reset,
  TX, global enable (+10), interrupt status (+14) and enable (+18).
  Global bit 0 gates enabled pending bits 30..26 (TX no ACK, TX ACK,
  RX overflow, RX error, RX full). Status writes clear selected ones,
  RX full follows the live signal and can reassert. The driver defines
  watchdog bit 31 but the RTL IRQ equation excludes it.

### Vendor IP and driver interactions

* UARTLite at 115200 baud (axi_uartlite_0 XCI). +00 pops RX, +04
  pushes TX, +08 reports status and +0c controls FIFO resets and IRQ
  enable. Compare QEMU hw/char/xilinx_uartlite.c.
* INTC: +00 ISR, +04 pending, +08 enable, +0c acknowledge, +10/+14
  set/clear enable, +18 vector and +1c master enable. Start masked.
  A high level can reassert after acknowledgement. Compare
  hw/intc/xilinx_intc.c and G intc.cpp.
* Timer channel 0: +00 control/status, +04 load and +08 counter.
  G timer.hpp programs a down counter with automatic reload and interrupts,
  10,000,000 ticks (nominally 100 ms). Clear the pending event by writing
  one to TINT. Compare hw/timer/xilinx_timer.c.
* Audio: H axi_dma_0 has MM2S only, no SG or DRE. G adma.hpp polls
  GPIO and DMA status. +00 controls run/reset, +04 reports status,
  +18 is the source and writing +28 starts a transfer of that byte count
  when running. H imports/audio_module/axis_acker8k.v takes 2,000 words/s
  at four samples per word and resets saved_value to 0x80808080.
  Check simple-mode support before reusing hw/dma/xilinx_axidma.c.
* Both VDMAs provide 16-bit MM2S streams without S2MM and use three frame stores (C_NUM_FSTORES). G vdma.hpp uses
  MM2S control/reset +00, status/IRQ acknowledgement +04, park pointer
  +28, vertical size +50, horizontal bytes +54, stride +58 and start
  addresses +5c/+60/+64. Program vertical size last to start the configured
  frame. Model reset completion and halted state before run. Verify
  interrupt coalescing and parking behavior with the BSP. The FIFO, video
  timing generator and physical gyros have no separate CPU apertures.

## Startup dependencies

G main.cc (main, main_game_final, init_all, registerAllIntrs),
game/controller.hpp, platform/disp_man.hpp and the drivers above:

```text
reset vectors + DDR startup -> UART greeting and vector check
  -> enable caches -> memory_init + font + allocation tests
  -> background VDMA -> foreground VDMA
  -> timer setup (callback polls audio DMA)
  -> controller setup (including PS/2) -> audio DMA setup
  -> register VDMA and timer handlers -> initialize INTC and exceptions
  -> game initialization and static drawing -> start audio
  -> wait for foreground frame count -> update and draw -> repeat
```

A zero reset word stops main. The first iteration can draw immediately.
Subsequent iterations sleep for 1666 microseconds while the foreground
count is unchanged. A working background display alone cannot advance
the game. Test foreground IRQ delivery independently of host rendering.

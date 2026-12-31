<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Gyro Racer acceptance record

Follow the [test instructions](README.md#end-to-end-acceptance) for the
build, launch commands and serial log locations.

## Inputs

* QEMU 10.0.13 with Gyro Racer board support, MicroBlaze little-endian
  TCG, Pixman, no display window and no host audio for the game runs.
* [Game](https://github.com/sudoytang/ece532_game_logic/commit/61cd49342fb0f7427ca7ba84577d304074c8d0bf)
  source tree 2b63e673358e92181dfed1734c3deb3e0ce81aeb. The locally
  built branch 35f94b8 and merged main commit have the same tree.
* [Hardware](https://github.com/sudoytang/ece532_gyro_racer/commit/a3e00dc7222db076a869f5c39e03a392bf8ef45d)
  and the standalone BSP's Xilinx 2018.3 driver revision
  5b3764e8eb42e543f411f6ec3ed31c7112c6e178.

## Startup and input

The first blocking MMIO read during bring-up was the background version
at 0x44a2002c. A zero version selected scatter/gather and the BSP
reported status 0x15. After bringing up the background, the same failure
moved to the foreground at 0x44a1002c. Both now initialize. Testing
keyboard self-test success matters separately because Controller::init
does not propagate keyboard initialization failures.

Selected UART lines from the d135624 run, in order, with repeats omitted:

```text
memory test ok!
Initializing Display Manager for VDMA #0...
Successfully Initialized Display Manager.
Initializing Display Manager for VDMA #1...
Successfully Initialized Display Manager.
Initialize Keyboard
ADMA Init finished.
All specified intr enabled.
Interrupt Vector: B0008001
[init_all] success.
Starting Game loop!
ADMA Send
WARNING: Car collision detected before updating!
GamePlay State Update: lap = 0, state = START
GamePlay State Update: lap = 0, state = HALFWAY
GamePlay State Update: lap = 1, state = HALFWAY
GamePlay State Update: lap = 1, state = END
[SOFT RESET] See you!
Starting Game loop!
```

The test selected separate virtual gyros through the options page and
steered the cars into each other. The game logged pre-existing overlap
during sustained opposing input. The cars remained close together and
their velocities converged. The test then selected the keyboard, drove
through the start line with S, and exercised the two-lap state machine
using checkpoint placement. The finish frame matched the last gameplay
frame. Software reset returned to the title with cleared bindings.

## Timing and limitations

At 40 MHz with 1056 by 628 total pixels, the target is 60.32 Hz.
Measurements use foreground ISR counts over host monotonic time at the
title after restart. Host load was varied by running additional TCG game
instances. These observations are specific to this cloud machine.

| QEMU commit | Window | IRQ count | Hz | Conditions |
|---|---:|---:|---:|---|
| 3150df4 | 120 s | 6905 | 57.54 | Before preserving scanout phase |
| 1cc2c2f | 30 s | 1808 | 60.27 | Concurrent game instance |
| 1cc2c2f | 60 s | 3618 | 60.30 | Concurrent instances for part of the run |
| 1cc2c2f | 180 s | 10855 | 60.30 | Same VM, second window |
| d135624 | 30 s | 1807 | 60.23 | Concurrent VM, PS/2 driving test |

The consecutive 60 and 180 second windows ran without a crash, a guest
status error or an extra restart. This was a four-minute title screen
check after gameplay and soft reset. It was not an endurance race.

The earlier timer scheduled each next frame relative to callback
completion. Preserving the clock phase removed that systematic drift.
The game still reports occasional skipped frames during redraws. In the
d135624 run it reported six two-frame skips across menu changes and the
race. The game converts finish frames to time assuming exactly 60 Hz.
These tests do not establish FPGA cycle timing or real-time guarantees.

The audio check used a synthetic unsigned pulse train and QEMU WAV
capture. No physical gyroscopes, speakers or interactive host GUI were
used. Full serial logs remain local build outputs.

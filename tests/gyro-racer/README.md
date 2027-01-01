# Gyro Racer development checks

## ML605 smoke test (issue #2)

From the QEMU v10.0.13 checkout root, with the prerequisites below on PATH:

```sh
python3 tests/gyro-racer/smoke.py
```

On the prepared ECE532 cloud machine, run `source /workspace/.ece532/activate`
first in Bash. On a fresh Debian 13 host install build-essential, git,
pkg-config, python3, python3-venv, ninja-build, meson, libglib2.0-dev,
libpixman-1-dev, libfdt-dev and zlib1g-dev. Allow Git access to GitLab
for QEMU's pinned Meson subprojects on first configure.

For the guest, only GNU as and ld are needed. Set `CROSS_COMPILE` to an
installed tool prefix (default `microblazeel-elf-`). To build these tools
from a verified GNU Binutils 2.44 release, install flex, bison and m4,
then run from an empty directory next to the extracted source:

```sh
../binutils-2.44/configure --target=microblazeel-elf --prefix="$HOME/mb" \
  --disable-nls --disable-werror --disable-gdb --disable-gprof \
  --disable-sim --disable-gprofng --disable-libctf
make -j4 MAKEINFO=true all-gas all-ld all-binutils
make MAKEINFO=true install-gas install-ld install-binutils
export PATH="$HOME/mb/bin:$PATH"
```

The runner configures only microblazeel-softmmu and runs Ninja on every
invocation (override parallelism with `JOBS`). It always executes
`build/gyro/qemu-system-microblazeel` by absolute path. It links a fresh
little-endian ELF at zero and uses the generic loader to set CPU 0's PC.
The guest multiplies 6 by 7, converts the product to decimal and sends a
line via the ML605 16550 at 0x83e01000. See
`hw/microblaze/petalogix_ml605_mmu.c`. The Nexys UARTLite has another
address and protocol. This test requires neither a game BSP nor a C++ compiler.

Expect `PASS: ML605 UART reported 42` and exit status 0. The disconnected
NIC warning and termination signal after capture are expected. The default
10-second deadline covers guest execution only. These checks must each
return nonzero after a successful build:

```sh
python3 tests/gyro-racer/smoke.py --expected 43
python3 tests/gyro-racer/smoke.py --timeout 0
```

## Board specification (issue #1)

See [the hardware map](hardware.md). With both reference repositories
checked out beside QEMU, verify the tables from the QEMU root:

```sh
python3 tests/gyro-racer/check_map.py
```

## Gyro Racer machine (issue #4)

```sh
python3 -B tests/gyro-racer/board.py
build/gyro/qemu-system-microblazeel -M nexys4ddr-gyro-racer \
    -display none -serial stdio -monitor none -kernel build/gyro/hello.elf
```

The first command builds the local emulator and hello.elf, checks the UART
line on cold boot and after a monitor reset, and rejects a non-ELF input.
The second command runs interactively until terminated. The ELF entry is
used on every reset. Without a kernel the reset address is zero. RAM is
fixed at 128 MiB of DDR plus the two BRAM regions. The test executes from
DDR and checks the last word and first byte of that word in each memory.

The CPU uses QEMU 10.0.13's latest MicroBlaze revision (10.0). The FPGA
uses 11.0. The test exercises hardware multiply including the high half,
divide, barrel shift, byte and halfword swaps, extended floating point,
pattern comparison and the MSR PVR presence bit. Cache maintenance is tested
for execution only. The model has no cycle-accurate cache. PVR is disabled
on the board, so software must not rely on direct PVR contents.

For the game replace the kernel path with
`../ece532_game_logic/build/game.elf` after following that checkout's
`bsp/README.md`. Expect the vector dump, `memory test ok!`, two VDMA
initializations, `ADMA Init finished.`, `[init_all] success.` and
`Starting Game loop!`. The earlier XST_DEVICE_BUSY (0x15) came from
the missing VDMA version at 0x44a2002c. Versions below 3 forced the
2018.3 BSP down the scatter/gather path. Both direct-mode channels now
advertise version 6.3. The minimal build supports screenshots via QMP.
For interactive play, configure a graphical frontend such as SDL and
replace `-display none` with `-display sdl`.

### Timer and interrupts

After smoke.py, run `python3 -B tests/gyro-racer/irq.py`. The dual timer
runs at 100 MHz. IRQ 1 is level sensitive, so clear TINT before IAR.
The CPU configuration (C_USE_INTERRUPT=2) supports fast interrupts.
The game uses XIntc_Connect and registers XIntc_InterruptHandler through
Xil_ExceptionRegisterHandler at the ordinary 0x10 vector. It does not
select fast vectors. The bare-metal probe exercises that normal entry and
rtid, while qtest checks the virtual clock at the expiry boundary.

### Background scanout

Use a Pixman build for `python3 -B tests/gyro-racer/video.py`. For a
pre-existing minimal build run `(cd build/gyro && sh config.status --enable-pixman)`
and rebuild with smoke.py. No window system is required. Without Pixman the
registers and frame IRQs still run, but there is no graphic console.
The fixed 800x600 mode reads ABGR4444 pixels only from DDR, once per
1056x628 pixel clocks at 40 MHz. The model covers direct MM2S, three
stores, parking, circular mode and frame-count interrupts. It does not
implement scatter/gather, delay interrupts or stream-level backpressure.

### Silent audio

Run `python3 -B tests/gyro-racer/audio.py` for MM2S, FIFO and clock
checks. With the adjacent ece532_game_logic BSP built, run
`bash tests/gyro-racer/audio-bsp.sh` to link the real ADMAManager,
TimerManager and INTC drivers with a zero-filled test buffer. Set
GAME_ROOT or EMBEDDEDSW for nonstandard locations. This smoke test runs
for four seconds and requires three successful callback transfers.

The sink drains one four-byte word every 500 microseconds. DMA reset
also flushes the simulated FIFO. The source must be aligned DDR.
Only the GPIO thresholds are visible to software. No host audio is opened.

### Foreground and sprites

Run `python3 -B tests/gyro-racer/layers.py` with Pixman. The two scanouts
sample DDR independently. The mixer selects foreground, background, then
black, treating any nonzero alpha as opaque. The sprite engine clears old
rectangles and writes whole tiles in table order, including transparent
pixels. For safety it clips at the screen edges. Commands finish within
the MMIO write, so there is no observable busy interval or bus contention.

### Controls

Run `python3 -B tests/gyro-racer/controls.py` to inject QMP key events.
In a graphical build, focus the guest display and use these keys.

| Keys | Function |
|---|---|
| Enter, arrows | Center and directional buttons, held until release |
| W A S D | PS/2 set 2 keyboard, including F0 break prefixes |
| I J K L | Gyro 0 up, left, down, right |
| T F G H | Gyro 1 up, left, down, right |
| 1 2 3 4 5 6 7 8 9 0 Z X C V B N | Toggle switches 0 through 15 |

Switches 0/1 and 15/14 request reset/calibration for gyros 0 and 1.
Switches 7/8 request menu/soft reset. The virtual sensors use signed
16-bit readings of -500, 0 or +500, matching the button impulse after
game scaling. They account for swapped axes and the second player's
reversed orientation. Opposite keys cancel. Release to recenter. An angle
reset clears that player's held directions until the next press. System
reset clears all controls. Z, drift and physical calibration are not
simulated. Only WASD reaches PS/2. The receive queue holds 32 bytes.

### Optional output

The default remains silent. To connect a host backend, for example on
a PulseAudio-enabled build, use `-audiodev pa,id=sink` with
`-M nexys4ddr-gyro-racer,audiodev=sink`. Run
`python3 -B tests/gyro-racer/sound.py` for a headless test. It sends
ten synthetic pulses through QEMU's WAV backend and compares both stereo
channels with the 8 kHz unsigned mono input. Host buffering is bounded
to 2048 bytes before QEMU mixing. Excess samples are dropped if the host
stalls. Underruns emit 0x80. DMA reset discards queued device samples
but cannot recall audio already delivered to the host.

### End-to-end acceptance

Use the game and hardware checkouts next to QEMU. Build the game with
its standalone BSP first. Run from the QEMU root with the cross tools
and QEMU build dependencies on PATH.

```sh
for test in check_map smoke board irq video layers controls audio sound
do
    python3 -B "tests/gyro-racer/$test.py" || exit 1
done
bash tests/gyro-racer/audio-bsp.sh
bash tests/gyro-racer/game.sh 30
```

The last command uses the guest compiler to extract field offsets, then
runs the unmodified game ELF under TCG. It checks startup, pause and
resume, menu pixels, controller binding, two-player collision, PS/2
driving, track boundaries, checkpoint progress, finish timing and a soft restart. The
test injects ordinary input through QMP. The wall and lap tests place the car
at map 0 test positions via qtest while the VM is stopped. This clears
velocity there, leaving race state and timers to the guest. This does
not exercise an autonomous drive around the entire track.

The four wall tests require the game collision fix from game PR #6.
The original v0.1.0 ELF fails the first wall check.

Arguments to game.sh are consecutive pacing windows in seconds after
the software restart. The default is three seconds. The foreground
interrupt count measures delivered frames, not physical screen refresh
or the number of updates the game finishes. The serial log is saved in
`build/gyro/acceptance.log` by default. Set GYRO_LOG to another filename
when running simultaneous instances. Compile the layout once before
starting concurrent tests. Subsequent runs can reuse it with

```sh
GYRO_LOG=second.log python3 -B tests/gyro-racer/game.py \
    ../ece532_game_logic/build/game.elf 60 180
```

Re-run game.sh after changing the game checkout or rebuilding its ELF.
See [the acceptance record](acceptance.md) for the tested revisions.

### macOS audio

Run the following from build/gyro with the desired game.elf. Check that
the first command lists coreaudio. If missing, add --enable-coreaudio to
the original configure command and rebuild the emulator.

```sh
./qemu-system-microblazeel -audiodev help
./qemu-system-microblazeel -M nexys4ddr-gyro-racer,audiodev=sound \
    -audiodev coreaudio,id=sound -display cocoa -monitor none \
    -serial stdio -kernel game.elf
```

Both the output backend and its connection to the machine are required.

#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Link a test entry point against objects from the game's bsp/build.sh.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$here/../../build/gyro
cd "${GAME_ROOT:-$here/../../../ece532_game_logic}"
emb=${EMBEDDEDSW:-build/embeddedsw}
drv=$emb/XilinxProcessorIPLib/drivers
bsp=$emb/lib/bsp/standalone/src
cxx=${CROSS_COMPILE:-microblazeel-elf-}g++
unset C_INCLUDE_PATH CPLUS_INCLUDE_PATH LIBRARY_PATH CPATH
"$cxx" -mlittle-endian -mcpu=v10.0 -O2 -std=gnu++17 -fno-exceptions \
    -fno-rtti -fno-use-cxa-atexit -DMICROBLAZE_EXCEPTIONS_G_H \
    -I bsp -I platform/microblaze -I "$bsp/common" -I "$bsp/microblaze" \
    -I "$drv/intc/src" -I "$drv/tmrctr/src" -I "$drv/axidma/src" \
    -include xil_printf.h -c "$here/audio.cc" -o "$out/audio.o"
"$cxx" -nostdlib -Wl,--gc-sections -T lscript.ld "$out/audio.o" \
    build/{start.S,runtime.c,config.c,intc.cpp}.o build/{x*,microblaze*}.o \
    -Wl,--start-group -lstdc++ -lm -lc -lgcc -Wl,--end-group -o "$out/audio.elf"
timeout 4 "$out/qemu-system-microblazeel" -M nexys4ddr-gyro-racer \
    -display none -monitor none -serial stdio -kernel "$out/audio.elf" \
    >"$out/audio.log" || test "$?" = 124
grep 'ADMA Init finished' "$out/audio.log"
grep 'PASS: timer-driven ADMAManager polling' "$out/audio.log"

#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Inspect the unmodified game ELF and exercise it under TCG.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$here/../../build/gyro
cd "${GAME_ROOT:-$here/../../../ece532_game_logic}"
emb=${EMBEDDEDSW:-build/embeddedsw}
drv=$emb/XilinxProcessorIPLib/drivers
bsp=$emb/lib/bsp/standalone/src
cxx=${CROSS_COMPILE:-microblazeel-elf-}g++
unset C_INCLUDE_PATH CPLUS_INCLUDE_PATH LIBRARY_PATH CPATH
hw=${GYRO_HW:-../ece532_gyro_racer}
ps2=$hw/ip_keyboard/axi_ps2_1.0/drivers/axi_ps2_v1_0/src
"$cxx" -mlittle-endian -mcpu=v10.0 -O0 -std=gnu++17 -fno-exceptions \
    -fno-rtti -fno-use-cxa-atexit -DMICROBLAZE_EXCEPTIONS_G_H \
    -Wno-invalid-offsetof -I . -I bsp -I "$bsp/common" -I "$bsp/microblaze" \
    -I "$drv/intc/src" -I "$drv/tmrctr/src" -I "$drv/axidma/src" \
    -I "$drv/axivdma/src" -I "$ps2" -include xil_printf.h \
    -c "$here/layout.cc" -o "$out/layout.o"
"${CROSS_COMPILE:-microblazeel-elf-}objcopy" -O binary -j .layout \
    "$out/layout.o" "$out/layout.bin"
"${CROSS_COMPILE:-microblazeel-elf-}nm" build/game.elf >"$out/game.nm"
python3 -B "$here/game.py" "$PWD/build/game.elf" "$@"

/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HW_MICROBLAZE_GYRO_H
#define HW_MICROBLAZE_GYRO_H

#include "qemu/units.h"

#define DDR_BASE  0x80000000ULL
#define DDR_SIZE  (128 * MiB)

void gyro_video_init(MemoryRegion *ram, DeviceState *intc);
void gyro_audio_init(MemoryRegion *ram, const char *backend);

#endif

/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Nexys 4 DDR Gyro Racer bare-metal platform. */
#include "qemu/osdep.h"
#include "qemu/units.h"
#include "qemu/error-report.h"
#include "qapi/error.h"
#include "cpu.h"
#include "elf.h"
#include "exec/address-spaces.h"
#include "hw/boards.h"
#include "hw/char/xilinx_uartlite.h"
#include "hw/loader.h"
#include "hw/qdev-properties.h"
#include "hw/sysbus.h"
#include "system/reset.h"
#include "system/system.h"
#include "gyro.h"

#define LMB_SIZE  (16 * KiB)
#define AXI_BASE  0xc0000000ULL
#define AXI_SIZE  (8 * KiB)
#define UART_BASE 0x40600000

typedef struct GyroBoot {
    CPUState *cpu;
    uint64_t entry;
    MemoryRegion lmb;
    MemoryRegion axi;
} GyroBoot;

static void gyro_reset(void *opaque)
{
    GyroBoot *boot = opaque;

    cpu_reset(boot->cpu);
    cpu_set_pc(boot->cpu, boot->entry);
}

static void gyro_init(MachineState *machine)
{
    MemoryRegion *mem = get_system_memory();
    GyroBoot *boot = g_new0(GyroBoot, 1);
    DeviceState *cpu = qdev_new(TYPE_MICROBLAZE_CPU);
    DeviceState *intc = qdev_new("xlnx.xps-intc");
    DeviceState *timer = qdev_new("xlnx.xps-timer");
    DeviceState *uart = qdev_new(TYPE_XILINX_UARTLITE);

    if (machine->ram_size != DDR_SIZE) {
        error_report("Gyro Racer requires 128 MiB of DDR");
        exit(EXIT_FAILURE);
    }
    qdev_prop_set_bit(cpu, "little-endian", true);
    qdev_prop_set_bit(cpu, "use-mmu", false);
    qdev_prop_set_bit(cpu, "dcache-writeback", true);
    qdev_prop_set_uint8(cpu, "pvr", C_PVR_NONE);
    qdev_prop_set_uint8(cpu, "use-fpu", 2);
    qdev_prop_set_uint8(cpu, "use-hw-mul", 2);
    qdev_realize(cpu, NULL, &error_fatal);
    boot->cpu = CPU(cpu);

    memory_region_init_ram(&boot->lmb, NULL, "gyro.lmb", LMB_SIZE,
                           &error_fatal);
    memory_region_init_ram(&boot->axi, NULL, "gyro.axi", AXI_SIZE,
                           &error_fatal);
    memory_region_add_subregion(mem, 0, &boot->lmb);
    memory_region_add_subregion(mem, DDR_BASE, machine->ram);
    memory_region_add_subregion(mem, AXI_BASE, &boot->axi);

    qdev_prop_set_enum(intc, "endianness", ENDIAN_MODE_LITTLE);
    qdev_prop_set_uint32(intc, "kind-of-intr", 0xffffffc1);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(intc), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(intc), 0, 0x41200000);
    sysbus_connect_irq(SYS_BUS_DEVICE(intc), 0,
                       qdev_get_gpio_in(cpu, MB_CPU_IRQ));

    qdev_prop_set_enum(timer, "endianness", ENDIAN_MODE_LITTLE);
    qdev_prop_set_uint32(timer, "clock-frequency", 100000000);
    sysbus_realize_and_unref(SYS_BUS_DEVICE(timer), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(timer), 0, 0x41c00000);
    sysbus_connect_irq(SYS_BUS_DEVICE(timer), 0, qdev_get_gpio_in(intc, 1));

    qdev_prop_set_enum(uart, "endianness", ENDIAN_MODE_LITTLE);
    qdev_prop_set_chr(uart, "chardev", serial_hd(0));
    sysbus_realize_and_unref(SYS_BUS_DEVICE(uart), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(uart), 0, UART_BASE);
    sysbus_connect_irq(SYS_BUS_DEVICE(uart), 0, qdev_get_gpio_in(intc, 0));

    gyro_video_init(machine->ram, intc);
    gyro_audio_init(machine->ram, machine->audiodev);
    sysbus_create_simple("gyro-input", -1, qdev_get_gpio_in(intc, 2));

    /* No Linux command line, DTB or address translation on this board. */
    if (machine->kernel_filename) {
        uint64_t entry;
        ssize_t size = load_elf(machine->kernel_filename, NULL, NULL, NULL,
                                &entry, NULL, NULL, NULL, ELFDATA2LSB,
                                EM_MICROBLAZE, 0, 0);

        if (size <= 0) {
            error_report("Cannot load MicroBlaze ELF '%s': %s",
                         machine->kernel_filename, load_elf_strerror(size));
            exit(EXIT_FAILURE);
        }
        if ((entry & 3) || (entry >= LMB_SIZE &&
                            entry - DDR_BASE >= DDR_SIZE &&
                            entry - AXI_BASE >= AXI_SIZE)) {
            error_report("Invalid Gyro Racer ELF entry 0x%" PRIx64, entry);
            exit(EXIT_FAILURE);
        }
        boot->entry = entry;
    }
    qemu_register_reset(gyro_reset, boot);
}

static void gyro_class_init(MachineClass *mc)
{
    mc->desc = "Nexys 4 DDR Gyro Racer (little endian)";
    mc->init = gyro_init;
    machine_add_audiodev_property(mc);
    mc->default_ram_id = "gyro.ddr";
    mc->default_ram_size = DDR_SIZE;
}

DEFINE_MACHINE("nexys4ddr-gyro-racer", gyro_class_init)

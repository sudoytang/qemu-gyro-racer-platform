/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Board-specific AXI VDMA direct register mode, MM2S only. */
#include "qemu/osdep.h"
#include "qemu/bswap.h"
#include "qemu/timer.h"
#include "hw/irq.h"
#include "hw/qdev-core.h"
#include "exec/address-spaces.h"
#include "exec/memory.h"
#include "system/reset.h"
#ifdef CONFIG_PIXMAN
#include "ui/console.h"
#endif
#include "gyro.h"

#define WIDTH 800
#define HEIGHT 600
#define FRAME_NS (1056 * 628 * 25LL) /* 40 MHz including blanking */

enum {
    CONTROL = 0, STATUS = 4, PARK = 0x28, VERSION = 0x2c,
    VSIZE = 0x50, HSIZE = 0x54, STRIDE = 0x58, START = 0x5c,
    RUN = 1, CIRCULAR = 2, RESET = 4, FRAME_LIMIT = 16,
    HALTED = 1, INTERNAL = 16, DECODE = 64, IOC = 0x1000, ERROR = 0x4000,
};

typedef struct GyroDisplay {
#ifdef CONFIG_PIXMAN
    QemuConsole *con;
    uint16_t pixels[2][HEIGHT][WIDTH];
#endif
    bool active[2];
} GyroDisplay;

typedef struct GyroVDMA {
    MemoryRegion io;
    qemu_irq irq;
    QEMUTimer *timer;
    int64_t deadline;
    uint8_t *ddr;
    uint32_t control, status, park, width, height, stride, addr[3];
    unsigned current, next, count;
    GyroDisplay *display;
    unsigned layer;
} GyroVDMA;

static void video_irq(GyroVDMA *s)
{
    qemu_set_irq(s->irq, !!(s->status & s->control & (IOC | ERROR)));
}

#ifdef CONFIG_PIXMAN
static const GraphicHwOps video_ops = {};

static void render(GyroVDMA *s, const uint8_t *src)
{
    GyroDisplay *d = s->display;
    DisplaySurface *surface = qemu_console_surface(d->con);

    d->active[s->layer] = src != NULL;
    for (int y = 0; y < HEIGHT; y++) {
        uint32_t *dst = surface_data(surface) + y * surface_stride(surface);

        if (src) {
            memcpy(d->pixels[s->layer][y], src + y * s->stride, WIDTH * 2);
        }
        for (int x = 0; x < WIDTH; x++) {
            /* vid_to_vga_mixer treats any nonzero alpha as opaque. */
            unsigned p = d->active[1] ? le16_to_cpu(d->pixels[1][y][x]) : 0;

            if (!(p & 0xf000)) {
                p = d->active[0] ? le16_to_cpu(d->pixels[0][y][x]) : 0;
            }
            dst[x] = (p & 0xf000) ?
                ((p & 15) << 16 | (p & 240) << 4 | ((p >> 8) & 15)) * 17 : 0;
        }
    }
    dpy_gfx_update(d->con, 0, 0, WIDTH, HEIGHT);
}
#else
static void render(GyroVDMA *s, const uint8_t *src)
{
}
#endif

static void video_tick(void *opaque)
{
    GyroVDMA *s = opaque;
    unsigned index = (s->control & CIRCULAR) ? s->next : s->park;
    unsigned threshold = extract32(s->control, 16, 8);
    uint64_t size = (HEIGHT - 1) * s->stride + WIDTH * 2;

    if (index >= 3 || s->width != WIDTH * 2 || s->height != HEIGHT ||
        s->stride < s->width) {
        s->status |= INTERNAL | ERROR;
    } else if (s->addr[index] < DDR_BASE ||
               s->addr[index] + size > DDR_BASE + DDR_SIZE) {
        s->status |= DECODE | ERROR;
    } else {
        render(s, s->ddr + (s->addr[index] - DDR_BASE));
        s->current = index;
        s->next = (index + 1) % 3;
        if (++s->count >= MAX(1u, threshold)) {
            s->count = 0;
            s->status |= IOC;
            if (s->control & FRAME_LIMIT) {
                s->control &= ~RUN;
            }
        }
    }
    if (s->status & ERROR) {
        s->control &= ~RUN;
    }
    if (s->control & RUN) {
        int64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);

        /* Keep the pixel clock phase across host rendering delays. */
        s->deadline += (1 + (now - s->deadline) / FRAME_NS) * FRAME_NS;
        timer_mod(s->timer, s->deadline);
    } else {
        s->status |= HALTED;
    }
    video_irq(s);
}

static void video_reset(void *opaque)
{
    GyroVDMA *s = opaque;

    timer_del(s->timer);
    s->control = 0x10002;
    s->status = HALTED;
    s->current = s->next = s->count = s->park = 0;
    s->width = s->height = s->stride = 0;
    memset(s->addr, 0, sizeof(s->addr));
    video_irq(s);
    render(s, NULL);
}

static uint64_t video_read(void *opaque, hwaddr off, unsigned size)
{
    GyroVDMA *s = opaque;

    switch (off) {
    case CONTROL:
        return s->control;
    case STATUS:
        return s->status;
    case VERSION:
        return 0x63000000;
    case PARK:
        return s->park | (s->current << 16);
    case HSIZE:
        return s->width;
    case VSIZE:
        return s->height;
    case STRIDE:
        return s->stride;
    case START ... START + 8:
        return s->addr[(off - START) / 4];
    default:
        return 0;
    }
}

static void video_write(void *opaque, hwaddr off, uint64_t val, unsigned size)
{
    GyroVDMA *s = opaque;

    switch (off) {
    case CONTROL:
        if (val & RESET) {
            video_reset(s);
            return;
        }
        s->control = val;
        if (val & RUN) {
            s->status &= ~HALTED;
        } else {
            timer_del(s->timer);
            s->status |= HALTED;
        }
        break;
    case STATUS:
        s->status &= ~(val & (IOC | ERROR | INTERNAL | DECODE));
        break;
    case PARK:
        s->park = val & 31;
        break;
    case HSIZE:
        s->width = val & 0xffff;
        break;
    case STRIDE:
        s->stride = val & 0xffff;
        break;
    case START ... START + 8:
        s->addr[(off - START) / 4] = val;
        break;
    case VSIZE:
        s->height = val & 0x1fff;
        if ((s->control & RUN) && !timer_pending(s->timer)) {
            s->deadline = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + FRAME_NS;
            timer_mod(s->timer, s->deadline);
        }
        break;
    }
    video_irq(s);
}

static const MemoryRegionOps video_mmio = {
    .read = video_read,
    .write = video_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = { .min_access_size = 4, .max_access_size = 4 },
};

/* The sprite engine writes DDR before scanout, including transparent pixels. */
typedef struct GyroSprites {
    MemoryRegion io;
    uint8_t *ddr;
    uint32_t regs[6];
    uint32_t previous[32];
} GyroSprites;

static bool in_ddr(uint64_t addr, unsigned length)
{
    return addr >= DDR_BASE && addr + length <= DDR_BASE + DDR_SIZE;
}

static void sprite_tile(GyroSprites *s, uint32_t entry, bool clear)
{
    unsigned side = entry & BIT(31) ? 32 : 16;
    unsigned x = extract32(entry, 0, 12);
    unsigned y = extract32(entry, 12, 12);
    unsigned index = extract32(entry, 24, 7);
    uint64_t tile = (uint64_t)s->regs[side == 16 ? 2 : 3] +
                    index * side * side * 2;
    uint8_t row[64] = {};

    if (x >= WIDTH || y >= HEIGHT ||
        (!clear && !in_ddr(tile, side * side * 2))) {
        return;
    }
    for (unsigned i = 0; i < side && y + i < HEIGHT; i++) {
        unsigned bytes = MIN(side, WIDTH - x) * 2;
        hwaddr dest = s->regs[5] + ((y + i) * WIDTH + x) * 2;

        if (!clear) {
            memcpy(row, s->ddr + (tile - DDR_BASE) + i * side * 2, bytes);
        }
        address_space_write(&address_space_memory, dest, MEMTXATTRS_UNSPECIFIED,
                            row, bytes);
    }
}

static void sprite_draw(GyroSprites *s)
{
    if (!in_ddr(s->regs[4], sizeof(s->previous)) ||
        !in_ddr(s->regs[5], WIDTH * HEIGHT * 2)) {
        return;
    }
    for (int i = 0; i < ARRAY_SIZE(s->previous); i++) {
        sprite_tile(s, s->previous[i], true);
    }
    for (int i = 0; i < ARRAY_SIZE(s->previous); i++) {
        s->previous[i] = ldl_le_p(s->ddr + (s->regs[4] - DDR_BASE) + 4 * i);
    }
    for (int i = 0; i < ARRAY_SIZE(s->previous); i++) {
        sprite_tile(s, s->previous[i], false);
    }
    if (s->regs[0] & 2) {
        s->regs[1] |= 4;
    }
}

static uint64_t sprite_read(void *opaque, hwaddr off, unsigned size)
{
    GyroSprites *s = opaque;

    return s->regs[off / 4] >> (8 * (off % 4));
}

static void sprite_write(void *opaque, hwaddr off, uint64_t val, unsigned size)
{
    GyroSprites *s = opaque;

    if (off == 0) {
        s->regs[0] = val & 2;
        if (val & 4) {
            s->regs[1] &= ~4;
        }
        if (val & 1) {
            sprite_draw(s);
        }
    } else if (off >= 8) {
        s->regs[off / 4] = deposit32(s->regs[off / 4], 8 * (off % 4),
                                     size * 8, val);
    }
}

static void sprite_reset(void *opaque)
{
    GyroSprites *s = opaque;

    memset(s->regs, 0, sizeof(s->regs));
    memset(s->previous, 0xff, sizeof(s->previous));
}

static const MemoryRegionOps sprite_ops = {
    .read = sprite_read,
    .write = sprite_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = { .min_access_size = 1, .max_access_size = 4 },
};

void gyro_video_init(MemoryRegion *ram, DeviceState *intc)
{
    GyroDisplay *d = g_new0(GyroDisplay, 1);
    GyroSprites *sprites = g_new0(GyroSprites, 1);

    sprites->ddr = memory_region_get_ram_ptr(ram);
    memory_region_init_io(&sprites->io, NULL, &sprite_ops, sprites,
                          "gyro.sprites", sizeof(sprites->regs));
    memory_region_add_subregion(get_system_memory(), 0x44a00000, &sprites->io);
    qemu_register_reset(sprite_reset, sprites);

#ifdef CONFIG_PIXMAN
    d->con = graphic_console_init(NULL, 0, &video_ops, d);
    qemu_console_resize(d->con, WIDTH, HEIGHT);
#endif
    for (int i = 0; i < 2; i++) {
        GyroVDMA *s = g_new0(GyroVDMA, 1);

        s->display = d;
        s->layer = i;
        s->ddr = memory_region_get_ram_ptr(ram);
        s->irq = qdev_get_gpio_in(intc, 3 + i);
        s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, video_tick, s);
        memory_region_init_io(&s->io, NULL, &video_mmio, s,
                              i ? "gyro.fg" : "gyro.bg", 0x100);
        memory_region_add_subregion(get_system_memory(),
                                    i ? 0x44a10000 : 0x44a20000, &s->io);
        qemu_register_reset(video_reset, s);
    }
}

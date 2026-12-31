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
    uint8_t *ddr;
    uint32_t control, status, park, width, height, stride, addr[3];
    unsigned frame, count;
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
    unsigned index = (s->control & CIRCULAR) ? s->frame : s->park;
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
        s->frame = (index + 1) % 3;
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
        timer_mod(s->timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + FRAME_NS);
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
    s->frame = s->count = s->park = 0;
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
        return s->park | ((s->control & CIRCULAR ? s->frame : s->park) << 16);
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
            timer_mod(s->timer, qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + FRAME_NS);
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

void gyro_video_init(MemoryRegion *ram, DeviceState *intc)
{
    GyroDisplay *d = g_new0(GyroDisplay, 1);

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

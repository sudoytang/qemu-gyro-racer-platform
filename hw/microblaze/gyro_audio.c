/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Direct-mode AXI DMA feeding a silent 8 kHz sink. */
#include "qemu/osdep.h"
#include "qemu/timer.h"
#include "exec/address-spaces.h"
#include "exec/memory.h"
#include "system/reset.h"
#include "gyro.h"

enum {
    RUN = 1, RESET = 4, HALTED = 1, IDLE = 2,
    INTERNAL = 16, DECODE = 64, IOC = 0x1000, ERROR = 0x4000,
    FIFO_WORDS = 1024, WORD_NS = 500000,
};

typedef struct GyroAudio {
    MemoryRegion dma, feedback;
    QEMUTimer *timer;
    int64_t deadline;
    uint8_t *ddr;
    uint32_t control, status, source, length;
    uint32_t cursor, remaining;
    uint32_t fifo[FIFO_WORDS];
    unsigned head, used;
} GyroAudio;

/* A full FIFO deasserts TREADY. Complete only after the last beat enters. */
static void audio_fill(GyroAudio *s)
{
    if (!s->remaining || !(s->control & RUN)) {
        return;
    }
    while (s->remaining && s->used < FIFO_WORDS) {
        unsigned tail = (s->head + s->used) % FIFO_WORDS;
        unsigned bytes = MIN(4u, s->remaining);

        s->fifo[tail] = 0x80808080;
        memcpy(&s->fifo[tail], s->ddr + s->cursor, bytes);
        s->cursor += bytes;
        s->remaining -= bytes;
        s->used++;
    }
    if (!s->remaining) {
        s->status |= IDLE | IOC;
    }
}

static void audio_tick(void *opaque)
{
    GyroAudio *s = opaque;
    int64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);

    do {
        s->head = (s->head + 1) % FIFO_WORDS;
        s->used--;
        audio_fill(s);
        s->deadline += WORD_NS;
    } while (s->used && s->deadline <= now);
    if (s->used) {
        timer_mod(s->timer, s->deadline);
    }
}

static void audio_reset(void *opaque)
{
    GyroAudio *s = opaque;

    timer_del(s->timer);
    s->control = s->source = s->length = s->remaining = 0;
    s->status = HALTED;
    s->head = s->used = 0;
}

static uint64_t dma_read(void *opaque, hwaddr off, unsigned size)
{
    GyroAudio *s = opaque;

    switch (off) {
    case 0:
        return s->control;
    case 4:
        return s->status;
    case 0x18:
        return s->source;
    case 0x28:
        return s->length;
    default:
        return 0;
    }
}

static void dma_write(void *opaque, hwaddr off, uint64_t val, unsigned size)
{
    GyroAudio *s = opaque;

    switch (off) {
    case 0:
        if (val & RESET) {
            audio_reset(s);
        } else if (val & RUN) {
            s->control = val;
            s->status &= ~HALTED;
        } else {
            s->control = val;
            s->remaining = 0;
            s->status = (s->status & ~IDLE) | HALTED;
        }
        break;
    case 4:
        s->status &= ~(val & (IOC | ERROR));
        break;
    case 0x18:
        s->source = val;
        break;
    case 0x28:
        if (!(s->control & RUN) || s->remaining || !(val & 0x3fff)) {
            return;
        }
        s->length = val & 0x3fff;
        s->status &= ~IDLE;
        if ((s->source & 3) || s->source < DDR_BASE ||
            s->source > DDR_BASE + DDR_SIZE - s->length) {
            s->status |= HALTED | ERROR | ((s->source & 3) ? INTERNAL : DECODE);
            s->control &= ~RUN;
            return;
        }
        s->cursor = s->source - DDR_BASE;
        s->remaining = s->length;
        audio_fill(s);
        if (!timer_pending(s->timer)) {
            s->deadline = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + WORD_NS;
            timer_mod(s->timer, s->deadline);
        }
        break;
    }
}

static uint64_t feedback_read(void *opaque, hwaddr off, unsigned size)
{
    GyroAudio *s = opaque;

    return (s->used <= 200) | ((s->used >= 800) << 1);
}

static void feedback_write(void *opaque, hwaddr off, uint64_t val, unsigned size)
{
    /* GPIO channel 2 is input-only. */
}

static const MemoryRegionOps dma_ops = {
    .read = dma_read,
    .write = dma_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = { .min_access_size = 4, .max_access_size = 4 },
};

static const MemoryRegionOps feedback_ops = {
    .read = feedback_read,
    .write = feedback_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = { .min_access_size = 4, .max_access_size = 4 },
};

void gyro_audio_init(MemoryRegion *ram)
{
    GyroAudio *s = g_new0(GyroAudio, 1);
    MemoryRegion *mem = get_system_memory();

    s->ddr = memory_region_get_ram_ptr(ram);
    s->timer = timer_new_ns(QEMU_CLOCK_VIRTUAL, audio_tick, s);
    memory_region_init_io(&s->dma, NULL, &dma_ops, s, "gyro.audio", 0x30);
    memory_region_add_subregion(mem, 0x41e00000, &s->dma);
    memory_region_init_io(&s->feedback, NULL, &feedback_ops, s, "gyro.fifo", 4);
    memory_region_add_subregion(mem, 0x40000008, &s->feedback);
    qemu_register_reset(audio_reset, s);
}

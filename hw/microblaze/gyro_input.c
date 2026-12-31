/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Nexys buttons, switches, two virtual tilt sensors and AXI PS/2. */
#include "qemu/osdep.h"
#include "hw/sysbus.h"
#include "hw/irq.h"
#include "ui/input.h"

#define TYPE_GYRO_INPUT "gyro-input"
OBJECT_DECLARE_SIMPLE_TYPE(GyroInput, GYRO_INPUT)

enum {
    CTRL = 0x40020000, RESET = 0x40000000, P1 = 0x44a30000,
    P2 = 0x44a40000, PS2 = 0x44a50000,
    RX = BIT(26), OVERFLOW = BIT(28), ACK = BIT(29),
};

typedef struct InputRegisters {
    uint32_t reset, buttons, switches, scratch[2];
    uint32_t gie, pending, enable;
    uint8_t queue[32];
    unsigned head, count;
    bool down[Q_KEY_CODE__MAX];
} InputRegisters;

typedef struct InputPort {
    MemoryRegion io;
    GyroInput *owner;
    hwaddr base;
} InputPort;

struct GyroInput {
    SysBusDevice parent_obj;
    InputPort ports[5];
    qemu_irq irq;
    InputRegisters r;
};

static void update_irq(GyroInput *s)
{
    InputRegisters *r = &s->r;

    r->pending = (r->pending & ~RX) | (r->count ? RX : 0);
    qemu_set_irq(s->irq, r->gie && (r->pending & r->enable & 0x7c000000));
}

static void input_reset(DeviceState *dev)
{
    GyroInput *s = GYRO_INPUT(dev);

    memset(&s->r, 0, sizeof(s->r));
    update_irq(s);
}

static const QKeyCode tilt[2][4] = {
    { Q_KEY_CODE_I, Q_KEY_CODE_K, Q_KEY_CODE_J, Q_KEY_CODE_L },
    { Q_KEY_CODE_T, Q_KEY_CODE_G, Q_KEY_CODE_F, Q_KEY_CODE_H },
};

static void input_event(DeviceState *dev, QemuConsole *src, InputEvent *evt)
{
    static const QKeyCode buttons[] = {
        Q_KEY_CODE_RET, Q_KEY_CODE_UP, Q_KEY_CODE_LEFT,
        Q_KEY_CODE_RIGHT, Q_KEY_CODE_DOWN,
    };
    static const QKeyCode switches[] = {
        Q_KEY_CODE_1, Q_KEY_CODE_2, Q_KEY_CODE_3, Q_KEY_CODE_4,
        Q_KEY_CODE_5, Q_KEY_CODE_6, Q_KEY_CODE_7, Q_KEY_CODE_8,
        Q_KEY_CODE_9, Q_KEY_CODE_0, Q_KEY_CODE_Z, Q_KEY_CODE_X,
        Q_KEY_CODE_C, Q_KEY_CODE_V, Q_KEY_CODE_B, Q_KEY_CODE_N,
    };
    GyroInput *s = GYRO_INPUT(dev);
    InputRegisters *r = &s->r;
    InputKeyEvent *key = evt->u.key.data;
    unsigned q = qemu_input_key_value_to_qcode(key->key);

    if (q >= Q_KEY_CODE__MAX || r->down[q] == key->down) {
        return;
    }
    r->down[q] = key->down;
    for (unsigned i = 0; i < ARRAY_SIZE(buttons); i++) {
        if (buttons[i] == q) {
            r->buttons = deposit32(r->buttons, i, 1, key->down);
            return;
        }
    }
    for (unsigned i = 0; i < ARRAY_SIZE(switches); i++) {
        if (switches[i] == q && key->down) {
            r->switches ^= BIT(i);
            return;
        }
    }
    if (q != Q_KEY_CODE_W && q != Q_KEY_CODE_A &&
        q != Q_KEY_CODE_S && q != Q_KEY_CODE_D) {
        return;
    }
    if (r->count + (key->down ? 1 : 2) > sizeof(r->queue)) {
        r->pending |= OVERFLOW;
    } else {
        if (!key->down) {
            r->queue[(r->head + r->count++) % sizeof(r->queue)] = 0xf0;
        }
        r->queue[(r->head + r->count++) % sizeof(r->queue)] =
            qemu_input_map_qcode_to_atset2[q];
    }
    update_irq(s);
}

static const QemuInputHandler handler = {
    .name = "Gyro Racer controls",
    .mask = INPUT_EVENT_MASK_KEY,
    .event = input_event,
};

static uint64_t input_read(void *opaque, hwaddr off, unsigned size)
{
    InputPort *port = opaque;
    GyroInput *s = port->owner;
    InputRegisters *r = &s->r;
    unsigned id = port->base == P2;
    unsigned axis = (off & 15) == 8 ? 2 : 0;
    uint8_t byte;

    switch (port->base + off) {
    case RESET:
        return r->reset;
    case CTRL:
        return r->buttons;
    case CTRL + 8:
        return r->switches;
    case P1:
    case P2:
        return r->scratch[id];
    case P1 + 4:
    case P1 + 8:
    case P2 + 4:
    case P2 + 8:
        /* gyro.hpp swaps X/Y. The game reverses both axes for player 2. */
        return (uint16_t)((r->down[tilt[id][axis + 1]] -
                           r->down[tilt[id][axis]]) * (id ? -500 : 500));
    case PS2 + 4:
        return r->count ? 4 : 8;
    case PS2 + 8:
        if (!r->count) {
            return 0;
        }
        byte = r->queue[r->head];
        r->head = (r->head + 1) % sizeof(r->queue);
        r->count--;
        update_irq(s);
        return byte;
    case PS2 + 16:
        return r->gie;
    case PS2 + 20:
        return r->pending;
    case PS2 + 24:
        return r->enable;
    default:
        return 0;
    }
}

static void input_write(void *opaque, hwaddr off, uint64_t val, unsigned size)
{
    InputPort *port = opaque;
    GyroInput *s = port->owner;
    InputRegisters *r = &s->r;

    switch (port->base + off) {
    case RESET:
        r->reset = val & 15;
        for (int i = 0; i < 2; i++) {
            if (val & BIT(2 * i + 1)) {
                for (int j = 0; j < 4; j++) {
                    r->down[tilt[i][j]] = false;
                }
            }
        }
        break;
    case P1:
    case P2:
        r->scratch[port->base == P2] = val;
        break;
    case PS2:
        if (val == 10) {
            r->gie = r->pending = r->enable = r->head = r->count = 0;
        }
        break;
    case PS2 + 12:
        r->pending |= ACK;
        break;
    case PS2 + 16:
        r->gie = val & 1;
        break;
    case PS2 + 20:
        r->pending &= ~val;
        break;
    case PS2 + 24:
        r->enable = val;
        break;
    }
    update_irq(s);
}

static const MemoryRegionOps input_ops = {
    .read = input_read,
    .write = input_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = { .min_access_size = 4, .max_access_size = 4 },
};

static void input_realize(DeviceState *dev, Error **errp)
{
    static const hwaddr bases[] = { RESET, CTRL, P1, P2, PS2 };
    GyroInput *s = GYRO_INPUT(dev);

    for (int i = 0; i < ARRAY_SIZE(bases); i++) {
        InputPort *port = &s->ports[i];

        port->base = bases[i];
        port->owner = s;
        memory_region_init_io(&port->io, OBJECT(s), &input_ops, port,
                              "gyro.input", i ? 32 : 4);
        sysbus_init_mmio(SYS_BUS_DEVICE(dev), &port->io);
        sysbus_mmio_map(SYS_BUS_DEVICE(dev), i, bases[i]);
    }
    sysbus_init_irq(SYS_BUS_DEVICE(dev), &s->irq);
    qemu_input_handler_register(dev, &handler);
}

static void input_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = input_realize;
    dc->user_creatable = false;
    device_class_set_legacy_reset(dc, input_reset);
}

static const TypeInfo input_type[] = {
    {
        .name = TYPE_GYRO_INPUT,
        .parent = TYPE_SYS_BUS_DEVICE,
        .instance_size = sizeof(GyroInput),
        .class_init = input_class_init,
    },
};

DEFINE_TYPES(input_type)

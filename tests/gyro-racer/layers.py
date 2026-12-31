# SPDX-License-Identifier: GPL-2.0-or-later
from video import BG, DDR, FRAME, INTC, configure, screen
from vm import board

FG = 0x44a10000
SPR = 0x44a00000
dest = DDR + 0x100000
table = DDR + 0x200000
small = table + 0x1000
large = small + 0x10000
red, green, blue, black = (bytes.fromhex(c) for c in
                           ('ff0000', '00ff00', '0000ff', '000000'))

with board() as vm:
    vm.write(INTC + 28, 3)
    vm.write(INTC + 8, 24)
    vm.write(DDR, 0xf00ff00f)
    configure(vm, BG, DDR)
    vm.step(FRAME // 2)
    configure(vm, FG, dest)
    vm.write(FG + 0x58, 1600)
    vm.cmd(f'memset {table:#x} 128 255')
    vm.cmd(f'write {small:#x} 512 0x' + 'f010' * 256)
    vm.cmd(f'write {large + 2048:#x} 2048 0x' + '00ff' * 1024)
    vm.write(table, 0)
    vm.write(table + 4, 0x81000001)
    vm.write(table + 8, (599 << 12) | 799)
    vm.write(small, 0x10f0000f)
    vm.write(dest + 960000, 0xaabbccdd)
    for i, addr in enumerate((small, large, table, dest)):
        vm.write(SPR + 8 + i * 4, addr)
    vm.write(SPR, 3)
    assert vm.read(SPR + 4) == 4
    vm.write(SPR, 4)
    assert vm.read(SPR + 4) == 0
    assert vm.read(dest + 960000) == 0xaabbccdd
    vm.step(FRAME // 2)
    assert vm.read(INTC + 4) == 8
    vm.step(FRAME // 2)
    assert vm.read(INTC + 4) == 24
    vm.write(BG + 4, 0x1000)
    vm.write(INTC + 12, 24)
    assert vm.read(INTC + 4) == 16
    pixels = screen(vm)
    assert pixels[:102] == red + blue * 32 + black
    assert pixels[2400:2406] == green + blue
    assert pixels[-3:] == black
    vm.write(table + 4, 0xffffffff)
    vm.write(small, 0x10f010f0)
    vm.write(SPR, 1)
    vm.step(FRAME)
    pixels = screen(vm)
    assert pixels[:51] == green * 16 + black
    assert pixels[-3:] == green
    vm.write(FG + 0x60, dest + 0x100000)
    vm.write(table, 0xff00ff00)
    vm.write(FG + 0x28, 1)
    assert vm.read(FG + 0x28) == 1
    vm.step(FRAME)
    assert vm.read(FG + 0x28) == 0x10001
    assert screen(vm)[:3] == blue
    vm.write(FG + 0x28, 0)
    vm.step(FRAME)
    assert screen(vm)[:3] == green
    # Circular mode visits all stores. READSTR tracks the displayed
    # frame, while READREF retains the parking request.
    vm.write(FG + 0x64, dest + 0x200000)
    vm.write(FG, 0x11003)
    for index, color in [(1, blue), (2, red), (0, green)]:
        vm.step(FRAME)
        assert vm.read(FG + 0x28) == index << 16
        assert screen(vm)[:3] == color
    vm.qmp('system_reset')
    assert vm.read(SPR + 20) == 0
print('PASS: sprite table, clipping, alpha, priority, parking and IRQ phase')

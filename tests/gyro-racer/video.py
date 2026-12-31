# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the entire 800x600 scanout, including line padding and IRQ pacing."""
import tempfile
from pathlib import Path

from vm import board

BG = 0x44a20000
INTC = 0x41200000
DDR = 0x80000000
FRAME = 1056 * 628 * 25


def configure(vm, base, addr, control=0x11001):
    vm.write(base + 0x5c, addr)
    vm.write(base + 0x54, 1600)
    vm.write(base + 0x58, 1616)
    vm.write(base, control)
    vm.write(base + 0x50, 600)


def screen(vm):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'screen.ppm'
        vm.qmp('screendump', filename=str(path))
        header, dims, maximum, pixels = path.read_bytes().split(b'\n', 3)
        assert (header, dims, maximum) == (b'P6', b'800 600', b'255')
        return pixels


def test():
    with board() as vm:
        vm.write(INTC + 28, 3)
        vm.write(INTC + 8, 8)
        line = '0ff0' * 200 + 'f0f0' * 200 + '00ff' * 200 + '21f3' * 200
        expected = b''.join(bytes(rgb) * 200 for rgb in
                            [(255, 0, 0), (0, 255, 0),
                             (0, 0, 255), (17, 34, 51)])
        for y in range(600):
            vm.cmd(f'write {DDR + y * 1616:#x} 1616 0x{line}' + 'ff' * 16)
        configure(vm, BG, DDR)
        for _ in range(3):
            vm.step(FRAME - 1)
            assert vm.read(INTC + 4) == 0
            vm.step(1)
            assert vm.read(INTC + 4) == 8
            vm.write(BG + 4, 0x1000)
            vm.write(INTC + 12, 8)
        assert screen(vm) == expected * 600
        vm.write(BG, 0)
        vm.step(FRAME)
        assert vm.read(BG + 4) == 1
        configure(vm, BG, DDR, 0x21011)
        vm.step(FRAME)
        assert vm.read(BG + 4) == 0
        vm.step(FRAME)
        assert vm.read(BG + 4) == 0x1001
        for addr in (0x44a20000, 0x87fffffc, 0xfffffffc):
            vm.write(BG, 4)
            configure(vm, BG, addr, 0x14001)
            vm.step(FRAME)
            assert vm.read(BG + 4) == 0x4041
        vm.qmp('system_reset')
        assert vm.read(BG + 4) == 1
        assert screen(vm) == bytes(800 * 600 * 3)
    print('PASS: padded ABGR4444 scanout, frame IRQs, stop, errors and reset')


if __name__ == '__main__':
    test()

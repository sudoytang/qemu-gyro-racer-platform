# SPDX-License-Identifier: GPL-2.0-or-later
from vm import board

INTC = 0x41200000
PS2 = 0x44a50000
GPIO = 0x40020000
P1 = 0x44a30000
P2 = 0x44a40000
RX = 1 << 26


def key(vm, code, down):
    data = dict(down=down, key=dict(type='qcode', data=code))
    vm.qmp('input-send-event', events=[dict(type='key', data=data)])


def test():
    with board() as vm:
        vm.write(INTC + 28, 3)
        vm.write(INTC + 8, 4)
        vm.write(PS2 + 24, RX)
        vm.write(PS2 + 16, 1)
        for code, scan in zip('wasd', [0x1d, 0x1c, 0x1b, 0x23]):
            key(vm, code, True)
            key(vm, code, False)
            for expected in [scan, 0xf0, scan]:
                assert vm.read(INTC + 4) == 4
                vm.write(PS2 + 20, RX)
                assert vm.read(PS2 + 20) == RX
                assert vm.read(PS2 + 8) == expected
                vm.write(INTC + 12, 4)
            assert vm.read(INTC + 4) == 0
            assert vm.read(PS2 + 4) == 8
        key(vm, 'up', True)
        key(vm, 'ret', True)
        assert vm.read(GPIO) == 3
        key(vm, 'up', False)
        assert vm.read(GPIO) == 1
        key(vm, '1', True)
        key(vm, '1', False)
        key(vm, 'n', True)
        assert vm.read(GPIO + 8) == 0x8001
        key(vm, 'l', True)
        key(vm, 't', True)
        assert vm.read(P1 + 8) == vm.read(P2 + 4) == 500
        assert vm.read(P1 + 4) == vm.read(P2 + 8) == 0
        vm.write(0x40000000, 2)
        vm.write(0x40000000, 0)
        assert vm.read(P1 + 8) == 0 and vm.read(P2 + 4) == 500
        key(vm, 'j', True)
        assert vm.read(P1 + 8) == 65536 - 500
        key(vm, 'w', True)
        vm.write(PS2, 10)
        assert vm.read(PS2 + 16) == vm.read(PS2 + 20) == vm.read(PS2 + 24) == 0
        vm.qmp('system_reset')
        for reg in (P1 + 8, P2 + 4, GPIO, GPIO + 8, PS2 + 20, INTC + 4):
            assert vm.read(reg) == 0
    print('PASS: PS/2, IRQ clearing, switches, buttons, dual tilt and reset')


if __name__ == '__main__':
    test()

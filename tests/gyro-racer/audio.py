# SPDX-License-Identifier: GPL-2.0-or-later
"""Simple MM2S and FIFO tests with a deterministic virtual clock."""
from vm import board

DMA = 0x41e00000
GPIO = 0x40000008
WORD = 500000

with board() as vm:
    assert vm.read(GPIO) == vm.read(DMA + 4) == 1
    vm.write(DMA + 24, 0x80000000)
    vm.write(DMA, 1)
    vm.write(DMA + 40, 4100)
    assert vm.read(DMA + 4) == 0
    assert vm.read(GPIO) == 2
    vm.step(WORD - 1)
    assert vm.read(DMA + 4) == 0
    vm.step(1)
    assert vm.read(DMA + 4) == 0x1002
    vm.write(DMA + 4, 0x1000)
    assert vm.read(DMA + 4) == 2
    vm.step(224 * WORD)
    assert vm.read(GPIO) == 2
    vm.step(WORD)
    assert vm.read(GPIO) == 0
    vm.step(598 * WORD)
    assert vm.read(GPIO) == 0
    vm.step(WORD)
    assert vm.read(GPIO) == 1
    vm.step(200 * WORD)
    for _ in range(40):
        vm.write(DMA + 40, 896)
        assert vm.read(DMA + 4) == 0x1002
        if vm.read(GPIO) & 2:
            vm.step(400000000)
            assert vm.read(GPIO) == 1
        else:
            vm.step(100000000)
    vm.write(DMA + 40, 8192)
    assert not vm.read(DMA + 4) & 2
    vm.write(DMA, 4)
    vm.step(1000000000)
    assert vm.read(DMA) == 0
    assert vm.read(GPIO) == vm.read(DMA + 4) == 1
    for src, error in [(0x80000002, 16), (0x87fffffc, 64), (DMA, 64)]:
        vm.write(DMA, 1)
        vm.write(DMA + 24, src)
        vm.write(DMA + 40, 896)
        assert vm.read(DMA + 4) == 0x4001 | error
        vm.qmp('system_reset')
print('PASS: audio DMA, backpressure, FIFO thresholds, polling and reset')

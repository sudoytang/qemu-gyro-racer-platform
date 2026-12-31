# SPDX-License-Identifier: GPL-2.0-or-later
import os
import select
import subprocess
import time

from smoke import BUILD, HERE, QEMU
from vm import BOARD, board

timer = 0x41c00000
intc = 0x41200000
with board() as vm:
    vm.write(intc + 28, 3)
    vm.write(intc + 8, 2)
    vm.write(timer + 4, 10000000)
    vm.write(timer, 0xd2)
    vm.step(50000000)
    vm.qmp('stop')
    count = vm.read(timer + 8)
    time.sleep(0.05)
    assert count == vm.read(timer + 8) == 5000000
    vm.qmp('cont')
    vm.step(49999990)
    assert vm.read(intc + 4) == 0
    vm.step(10)
    assert vm.read(intc + 4) == 2
    vm.write(intc + 12, 2)
    assert vm.read(intc + 4) == 2  # Level remains high.
    vm.write(timer, 0x92)  # Mask the timer without acknowledging TINT.
    vm.write(intc + 12, 2)
    assert vm.read(intc + 4) == 0
    assert vm.read(timer) & 0x100
    vm.write(timer, 0xd2)
    assert vm.read(intc + 4) == 2
    vm.write(timer, 0x152)  # Stop and acknowledge the timer.
    vm.write(intc + 12, 2)
    vm.step(200000000)
    assert vm.read(intc + 4) == 0
    vm.write(timer, 0xd2)
    vm.step(100000000)
    assert vm.read(intc + 4) == 2
    vm.qmp('system_reset')
    vm.step(200000000)
    assert vm.read(timer) == vm.read(intc) == vm.read(intc + 28) == 0

prefix = os.getenv('CROSS_COMPILE', 'microblazeel-elf-')
subprocess.run([prefix + 'as', '-mlittle-endian', '-o', 'irq.o',
                HERE / 'irq.s'], cwd=BUILD, check=True)
subprocess.run([prefix + 'ld', '-EL', '-Ttext=0', '-o', 'irq.elf',
                'irq.o'], cwd=BUILD, check=True)
with subprocess.Popen([QEMU, '-M', BOARD, '-display', 'none', '-monitor',
                       'none', '-serial', 'stdio', '-kernel',
                       BUILD / 'irq.elf'],
                      stdout=subprocess.PIPE) as proc:
    try:
        for _ in range(3):
            assert select.select([proc.stdout], [], [], 3)[0]
            assert os.read(proc.stdout.fileno(), 1) == b'T'
    finally:
        proc.terminate()
print('PASS: masked IRQ, vector 0x10, retrigger, pause and reset')

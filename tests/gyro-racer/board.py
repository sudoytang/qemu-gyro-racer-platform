#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the board twice in one VM, including a system reset."""
import os
import subprocess
import tempfile
import time
from pathlib import Path

from smoke import BUILD, HERE, QEMU, build


def expect_boot(vm, uart, count):
    expected = b'PASS: LMB DDR AXI CPU\n' * count
    deadline = time.monotonic() + 10
    while vm.poll() is None and time.monotonic() < deadline:
        output = uart.read_bytes()
        if output == expected:
            return
        if not expected.startswith(output):
            break
        time.sleep(0.02)
    raise SystemExit(f'Boot {count} failed: {uart.read_bytes()!r}')


def test():
    build()
    prefix = os.getenv('CROSS_COMPILE', 'microblazeel-elf-')
    subprocess.run([prefix + 'as', '-mlittle-endian', '-o', 'hello.o',
                    HERE / 'hello.s'], cwd=BUILD, check=True)
    subprocess.run([prefix + 'ld', '-EL', '-Ttext=0x80000000', '-o',
                    'hello.elf', 'hello.o'], cwd=BUILD, check=True)
    cmd = [QEMU, '-M', 'nexys4ddr-gyro-racer', '-display', 'none']
    with tempfile.TemporaryDirectory() as tmp:
        uart = Path(tmp) / 'serial'
        uart.touch()
        with subprocess.Popen(cmd + ['-serial', f'file:{uart}', '-monitor',
                                     'stdio', '-kernel', 'hello.elf'],
                              cwd=BUILD, stdin=subprocess.PIPE,
                              stdout=subprocess.DEVNULL) as vm:
            try:
                expect_boot(vm, uart, 1)
                vm.stdin.write(b'system_reset\n')
                vm.stdin.flush()
                expect_boot(vm, uart, 2)
            finally:
                vm.terminate()
                try:
                    vm.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    vm.kill()
    invalid = subprocess.run(cmd + ['-kernel', HERE / 'hello.s'],
                             capture_output=True, timeout=5)
    if not invalid.returncode or b'Cannot load MicroBlaze ELF' not in invalid.stderr:
        raise SystemExit(f'Unexpected invalid ELF behavior: {invalid.stderr!r}')
    print('PASS: cold boot, system reset and invalid ELF rejection')


if __name__ == '__main__':
    test()

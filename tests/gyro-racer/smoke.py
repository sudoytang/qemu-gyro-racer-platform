#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the local MicroBlaze target and check a bare-metal UART result."""
import argparse
import os
from pathlib import Path
import select
import subprocess
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BUILD = ROOT / 'build' / 'gyro'
QEMU = BUILD / 'qemu-system-microblazeel'


def build():
    BUILD.mkdir(parents=True, exist_ok=True)
    if not (BUILD / 'build.ninja').exists():
        subprocess.run([ROOT / 'configure', '--target-list=microblazeel-softmmu',
                        '--without-default-features', '--enable-tcg',
                        '--enable-system', '--enable-pixman',
                        '--enable-fdt=system',
                        '--disable-werror'], cwd=BUILD, check=True)
    subprocess.run(['ninja', '-j', os.getenv('JOBS', '4'), QEMU.name],
                   cwd=BUILD, check=True)
    prefix = os.getenv('CROSS_COMPILE', 'microblazeel-elf-')
    for name in ('ml605', 'fcmp'):
        subprocess.run([prefix + 'as', '-mlittle-endian', '-o', name + '.o',
                        HERE / (name + '.s')], cwd=BUILD, check=True)
        subprocess.run([prefix + 'ld', '-EL', '-Ttext=0', '-o', name + '.elf',
                        name + '.o'], cwd=BUILD, check=True)


def check_uart(timeout, expected, image='ml605.elf'):
    # The guest loops forever after writing one line. Never accept a timeout
    # as success, even if a partial line contains the expected digits.
    cmd = [QEMU, '-M', 'petalogix-ml605', '-display', 'none', '-nic', 'none',
           '-monitor', 'none', '-serial', 'stdio', '-device',
           f'loader,file={image},cpu-num=0']
    print('Running', QEMU, flush=True)
    with subprocess.Popen(cmd, cwd=BUILD, stdout=subprocess.PIPE,
                          stdin=subprocess.DEVNULL) as vm:
        try:
            deadline = time.monotonic() + timeout
            line = bytearray()
            while not line.endswith(b'\n'):
                left = deadline - time.monotonic()
                if left <= 0 or not select.select([vm.stdout], [], [], left)[0]:
                    raise SystemExit(f'UART timeout after {timeout}s: {line!r}')
                byte = os.read(vm.stdout.fileno(), 1)
                if not byte or len(line) >= 64:
                    raise SystemExit(f'Invalid or incomplete UART line: {line!r}')
                line.extend(byte)
            if line != expected.encode() + b'\n':
                raise SystemExit(f'Expected {expected!r}, received {line!r}')
            print(f'PASS: ML605 UART reported {expected}')
        finally:
            vm.terminate()
            try:
                vm.wait(timeout=2)
            except subprocess.TimeoutExpired:
                vm.kill()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--timeout', type=float, default=10)
    parser.add_argument('--expected', default='42')
    args = parser.parse_args()
    build()
    check_uart(args.timeout, args.expected)
    check_uart(args.timeout, '110000110101', 'fcmp.elf')

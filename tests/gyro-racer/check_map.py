#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the documented CPU map with Vivado and the game source."""
import json
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
WORKSPACE = HERE.parents[2]
HW = WORKSPACE / 'ece532_gyro_racer' / 'final' / 'gyro_racer_proj'
BD = HW / 'gyro_racer.srcs' / 'sources_1' / 'bd' / 'design_1' / 'design_1.bd'
GAME = WORKSPACE / 'ece532_game_logic'


def verify(design, doc):
    segments = design['addressing']['/microblaze_0']['address_spaces'][
        'Data']['segments']
    regions = []
    for seg in segments.values():
        base = int(seg['offset'], 0)
        size = seg['range']
        length = int(size[:-1]) * {'K': 1024, 'M': 1024**2}[size[-1]]
        regions.append((base, base + length - 1, seg['address_block'].split('/')[1]))
    regions.sort()
    for prev, curr in zip(regions, regions[1:]):
        if prev[1] >= curr[0]:
            raise ValueError(f'Overlap: {prev} and {curr}')
    rows = re.findall(r'^\| (\w+) \| ([0-9a-f]{8}) \| ([0-9a-f]{8}) \|', doc, re.M)
    recorded = [(int(a, 16), int(b, 16), n) for n, a, b in rows]
    if recorded != regions or not regions:
        raise ValueError(f'CPU map mismatch. Vivado reports {regions}')

    irqs = []
    for net in design['nets'].values():
        for port in net['ports']:
            match = re.fullmatch(r'interrupts_concat/In(\d+)', port)
            if match:
                sources = [p for p in net['ports'] if p != port
                           and not p.startswith('ila_')]
                source, = sources
                irqs.append((int(match[1]), source))
    rows = re.findall(r'^\| (\d+) \| (\S+) \|', doc, re.M)
    if sorted(irqs) != [(int(i), p) for i, p in rows] or not irqs:
        raise ValueError(f'IRQ map mismatch. Vivado reports {irqs}')

    linker = (GAME / 'lscript.ld').read_text()
    ranges = re.findall(r'ORIGIN\s*=\s*(0x\w+),\s*LENGTH\s*=\s*(0x\w+)', linker)
    memories = {"microblaze_0_local_memory", "mig_7series_0", "axi_bram_ctrl_0"}
    ram = [(max(a, 0x50), b) for a, b, name in regions if name in memories]
    if sorted((int(a, 16), int(a, 16) + int(s, 16) - 1)
              for a, s in ranges) != ram:
        raise ValueError('Linker memory regions disagree with the board map')

    output = subprocess.check_output(
        ['git', 'grep', '-hoE', 'XPAR_[A-Za-z0-9_]+', '--',
         '*.cc', '*.cpp', '*.c', '*.h', '*.hpp', ':(exclude)bsp'], cwd=GAME, text=True)
    symbols = {s[5:] for s in output.splitlines()}
    missing = symbols - set(re.findall(r'\b[A-Z][A-Z0-9_]+\b', doc))
    if missing:
        raise ValueError(f'Undocumented BSP symbols: {sorted(missing)}')
    print(f'PASS: {len(regions)} disjoint regions, {len(irqs)} IRQs, '
          f'{len(ranges)} linker ranges and {len(symbols)} BSP symbols')


if __name__ == '__main__':
    verify(json.loads(BD.read_text())['design'], (HERE / 'hardware.md').read_text())

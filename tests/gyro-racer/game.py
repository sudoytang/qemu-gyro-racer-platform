# SPDX-License-Identifier: GPL-2.0-or-later
"""Guest integration test using QMP keys and qtest memory inspection."""
import struct
import sys
import time

from controls import key
from smoke import BUILD
from video import screen
from vm import board

symbols = {row[2]: int(row[0], 16)
           for line in (BUILD / 'game.nm').read_text().splitlines()
           if len(row := line.split()) == 3 and row[2] in ('game', 'm_fg')}
(menu, option, bindings, play, stamp, finish, states, x, y, vx, vy, second,
 count) = struct.unpack('<13I', (BUILD / 'layout.bin').read_bytes())
game = symbols['game']
race = game + play
frames = symbols['m_fg'] + count
log = BUILD / 'acceptance.log'


def wait(condition, timeout=4):
    end = time.monotonic() + timeout
    while not condition():
        if time.monotonic() > end:
            raise TimeoutError(log.read_text()[-500:])
        time.sleep(.01)


def tap(code):
    key(vm, code, True)
    time.sleep(.10)
    key(vm, code, False)
    time.sleep(.10)


def position(offset, player=0):
    value = vm.read(race + offset + player * 4)
    return struct.unpack('<f', value.to_bytes(4, 'little'))[0]


with board('-kernel', sys.argv[1], accel='tcg', serial=f'file:{log}') as vm:
    wait(lambda: 'Starting Game loop!' in log.read_text())
    wait(lambda: vm.read(frames) >= 10)
    assert '[init_all] success.' in log.read_text()
    assert 'FAILED' not in log.read_text()
    assert vm.read(game) == 0
    title = screen(vm)
    assert len(set(title)) > 8
    tap('up')
    assert vm.read(game + menu) == 2 and screen(vm) != title
    tap('ret')
    assert vm.read(game) == 1
    for code in ('up', 'up', 'ret', 'up', 'left', 'ret'):
        tap(code)
    assert vm.read(game + bindings) == 1
    assert vm.read(game + bindings + 4) == 2
    for code in ('down', 'down', 'down', 'ret'):
        tap(code)
    assert vm.read(game) == 0
    tap('up')
    tap('ret')
    assert vm.read(game) == 2 and vm.read(race + second) & 1
    print('PASS: title, menu, options and two-player startup', flush=True)
    key(vm, 'l', True)
    key(vm, 'f', True)
    time.sleep(.55)
    key(vm, 'l', False)
    key(vm, 'f', False)
    print(position(x), position(x, 1), position(vx), position(vx, 1))

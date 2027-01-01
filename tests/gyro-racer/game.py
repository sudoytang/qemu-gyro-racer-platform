# SPDX-License-Identifier: GPL-2.0-or-later
"""Guest integration test using QMP keys and qtest memory inspection."""
import os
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
log = BUILD / os.getenv('GYRO_LOG', 'acceptance.log')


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


def place_car(px, py):
    vm.qmp('stop')
    for off, value in [(x, px), (y, py), (vx, 0), (vy, 0)]:
        bits = int.from_bytes(struct.pack('<f', value), 'little')
        vm.write(race + off, bits)
    before = vm.read(race + stamp)
    vm.qmp('cont')
    return before


with board('-kernel', sys.argv[1], accel='tcg', serial=f'file:{log}') as vm:
    wait(lambda: 'Starting Game loop!' in log.read_text())
    wait(lambda: vm.read(frames) >= 10)
    assert '[init_all] success.' in log.read_text()
    assert 'FAILED' not in log.read_text()
    assert vm.read(game) == 0
    vm.qmp('stop')
    timer = 0x41c00008
    frozen = vm.read(timer), vm.read(frames)
    time.sleep(.15)
    assert frozen == (vm.read(timer), vm.read(frames))
    vm.qmp('cont')
    wait(lambda: vm.read(frames) > frozen[1])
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
    assert position(x) > 400 and position(x, 1) < 440
    assert 18 < position(x, 1) - position(x) < 24
    assert abs(position(vx) - position(vx, 1)) < .25
    print('PASS: opposing tilt inputs and car collision', flush=True)
    tap('8')
    tap('8')
    assert vm.read(game) == 0
    # Return to options, select the PS/2 keyboard for car 0, and race.
    for code in ('down', 'ret', 'up', 'up', 'up', 'right', 'right', 'ret'):
        tap(code)
    assert vm.read(game + bindings) == 8
    for code in ('down', 'down', 'down', 'ret', 'down', 'ret'):
        tap(code)
    assert vm.read(game) == 2 and not vm.read(race + second) & 1
    # The first sprite is car 0 on a fresh one-player start. Check
    # the actual packed coordinates in DDR, not just the physics state.
    table = vm.read(0x44a00010)
    assert 0x80000000 <= table <= 0x87fffffc
    entry = vm.read(table)
    assert (entry & 0xfff, (entry >> 12) & 0xfff) == (400, 300)
    key(vm, 's', True)
    wait(lambda: vm.read(race + states + 4) == 1)
    key(vm, 's', False)
    # Sample a completed draw. Allow for FINT rounding and one frame
    # between the physics update and the sprite table write.
    vm.qmp('stop')
    sprite_y = (vm.read(table) >> 12) & 0xfff
    car_y = position(y)
    vm.qmp('cont')
    assert car_y > 300 and abs(sprite_y - car_y) <= 4, (sprite_y, car_y)
    print('PASS: one-player PS/2 driving and start line', flush=True)

    # Hold each direction for 120 frames. The limits are the last
    # legal car origins for the 22x8 hitbox on track 0.
    for code, axis, limit in [('d', x, 469), ('a', x, 373),
                              ('w', y, 143), ('s', y, 550)]:
        place_car(400, 300)
        key(vm, code, True)
        start = vm.read(race + stamp)
        wait(lambda: vm.read(race + stamp) >= start + 120)
        key(vm, code, False)
        actual = position(axis)
        assert abs(actual - limit) < 1, (code, actual, limit)
        time.sleep(.1)
    print('PASS: four track boundaries under sustained input', flush=True)

    # Place the car on map 0 triggers. The guest still owns lap state,
    # frame counters, collision logic and the transition to results.
    for px, py, state in [(440, 34, 2), (400, 322, 1),
                          (440, 34, 2), (400, 322, 3)]:
        before = place_car(px, py)
        wait(lambda: vm.read(race + states + 4) == state)
    wait(lambda: vm.read(game) == 3)
    assert before <= vm.read(race + finish) == vm.read(race + stamp)
    assert vm.read(race + states + 8) == 1
    print('PASS: two laps and finish frame via checkpoints', flush=True)
    key(vm, '9', True)
    key(vm, '9', False)
    wait(lambda: '[SOFT RESET]' in log.read_text())
    key(vm, '9', True)
    key(vm, '9', False)
    wait(lambda: log.read_text().count('Starting Game loop!') >= 2)
    time.sleep(.4)
    assert vm.read(game) == 0
    assert vm.read(game + bindings) == 0
    print('PASS: software restart', flush=True)
    for duration in map(int, sys.argv[2:] or ['3']):
        start = time.monotonic()
        first = vm.read(frames)
        time.sleep(duration)
        delta = vm.read(frames) - first
        elapsed = time.monotonic() - start
        print(f'{delta} IRQs in {elapsed:.2f}s: {delta/elapsed:.2f} Hz',
              flush=True)
        assert 40 < delta / elapsed < 65
    assert 'ADMA Send' in log.read_text()
    assert 'Status Error' not in log.read_text()

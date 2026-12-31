# SPDX-License-Identifier: GPL-2.0-or-later
"""Deterministic board tests using qtest and QMP."""
import json
import socket
import subprocess
import tempfile
from contextlib import contextmanager
from pathlib import Path

from smoke import QEMU

BOARD = 'nexys4ddr-gyro-racer'


class VM:
    def __init__(self, proc, stream):
        self.proc = proc
        self.stream = stream
        assert 'QMP' in json.loads(proc.stdout.readline())
        self.qmp('qmp_capabilities')

    def qmp(self, command, **args):
        request = dict(execute=command, arguments=args)
        print(json.dumps(request), file=self.proc.stdin, flush=True)
        while True:
            result = json.loads(self.proc.stdout.readline())
            if 'event' not in result:
                assert 'return' in result, result
                return result['return']

    def cmd(self, line):
        self.stream.write((line + '\n').encode())
        result = self.stream.readline().decode().split()
        assert result and result[0] == 'OK', (line, result)
        if len(result) > 1:
            return int(result[1], 0)

    def read(self, addr):
        return self.cmd(f'readl {addr:#x}')

    def write(self, addr, value):
        self.cmd(f'writel {addr:#x} {value:#x}')

    def step(self, ns):
        return self.cmd(f'clock_step {ns}')


@contextmanager
def board(*extra, accel='qtest', serial='none'):
    listener = socket.socket(socket.AF_UNIX)
    with tempfile.TemporaryDirectory() as tmp, listener as sock:
        path = str(Path(tmp) / 'test')
        sock.bind(path)
        sock.listen()
        sock.settimeout(5)
        cmd = [QEMU, '-M', BOARD, *extra, '-accel', accel, '-serial', serial,
               '-display', 'none', '-qmp', 'stdio', '-monitor', 'none',
               '-qtest', 'unix:' + path, '-qtest-log', 'none']
        with subprocess.Popen(cmd, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE,
                              text=True) as proc:
            try:
                with sock.accept()[0] as conn:
                    conn.settimeout(5)
                    with conn.makefile('rwb', buffering=0) as stream:
                        vm = VM(proc, stream)
                        try:
                            yield vm
                        finally:
                            vm.qmp('quit')
                            proc.wait(timeout=5)
            finally:
                proc.terminate()
                proc.wait(timeout=5)

# SPDX-License-Identifier: GPL-2.0-or-later
"""Capture synthetic pulses with QEMU's WAV backend."""
import tempfile
import wave
from pathlib import Path

from vm import board

DMA = 0x41e00000
DDR = 0x80000000
pulse = bytes([96, 112, 144, 160]) + bytes([128]) * 76
data = pulse * 10

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'pulses.wav'
    out = (f'wav,id=sink,path={path},out.frequency=8000,'
           'out.channels=2,out.format=u8')
    with board('-audiodev', out, '-machine', 'audiodev=sink') as vm:
        vm.cmd(f'write {DDR:#x} {len(data)} 0x{data.hex()}')
        vm.write(DMA + 24, DDR)
        vm.write(DMA, 1)
        vm.write(DMA + 40, len(data))
        for i in range(400):
            if i == 50:
                vm.qmp("stop")
                vm.qmp("cont")
            vm.step(500000)
        vm.write(DMA, 4)
    with wave.open(str(path)) as wav:
        assert wav.getframerate() == 8000
        assert wav.getsampwidth() == 1 and wav.getnchannels() == 2
        pcm = wav.readframes(wav.getnframes())
        assert pcm[::2] == pcm[1::2]
        pcm = pcm[::2]
        assert pcm.startswith(data)
        assert len(pcm) >= 1200
        assert set(pcm[len(data):]) == {128}
print('PASS: unsigned mono sample order, pulse spacing and silent underrun')

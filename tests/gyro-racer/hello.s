/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Run from DDR so that LMB and AXI BRAM can be tested independently. */
.global _start
.text
.macro check reg, value
    xori r12, \reg, \value
    bnei r12, fail
.endm

.macro memory address, value
    addik r7, r0, \address
    addik r8, r0, \value
    swi r8, r7, 0
    lwi r9, r7, 0
    check r9, \value
    lbui r9, r7, 0
    check r9, (\value & 255)
.endm

_start:
    addik r5, r0, 0x40600004
    memory 0x3ffc, 0x12345678
    memory 0x87fffffc, 0x90123456
    memory 0xc0001ffc, 0xabcdef12

    addik r3, r0, 9
    addik r4, r0, 3
    idiv r6, r4, r3
    check r6, 3
    mul r6, r4, r3
    check r6, 27
    addik r7, r0, -1
    mulhu r6, r7, r7
    check r6, -2
    bslli r6, r4, 8
    check r6, 768
    swapb r6, r4
    check r6, 0x03000000
    swaph r6, r4
    check r6, 0x00030000
    flt r6, r3
    fsqrt r6, r6
    fint r6, r6
    check r6, 3
    pcmpeq r6, r3, r3
    check r6, 1
    wdc.flush r0, r0
    wic r0, r0
    mfs r6, rmsr
    andi r6, r6, 0x400
    check r6, 0
    addik r6, r0, success
    bri print
fail:
    addik r6, r0, failure
print:
    lbui r3, r6, 0
    beqi r3, halt
    swi r3, r5, 0
    addik r6, r6, 1
    bri print
halt:
    bri halt
success:
    .asciz "PASS: LMB DDR AXI CPU\n"
failure:
    .asciz "FAIL\n"

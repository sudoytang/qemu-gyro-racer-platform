/* SPDX-License-Identifier: GPL-2.0-or-later */
.global _start
.text
_start:
    bri setup
.org 0x10
    bri handler
setup:
    addik r5, r0, 0x41c00000
    addik r6, r0, 0x41200000
    addik r7, r0, 0x40600000
    addik r8, r0, 3
    swi r8, r6, 28
    addik r8, r0, 1000000
    swi r8, r5, 4
    addik r8, r0, 0xd2
    swi r8, r5, 0
    msrset r0, 2
masked:
    lwi r9, r6, 0
    andi r9, r9, 2
    beqi r9, masked
    lwi r10, r6, 4
    bnei r10, fail
    swi r9, r6, 16
wait:
    bri wait
handler:
    lwi r11, r6, 24
    addik r11, r11, -1
    bnei r11, fail
    lwi r11, r5, 0
    andi r12, r11, 0x100
    beqi r12, fail
    swi r11, r5, 0
    swi r9, r6, 12
    addik r11, r0, 84
    swi r11, r7, 4
    rtid r14, 0
    nop
fail:
    addik r11, r0, 70
    swi r11, r7, 4
    bri wait

/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ML605 16550 transmit register. Emit the product as two decimal digits. */
.global _start
.text
_start:
    addik r5, r0, 0x83e01000
    addik r3, r0, 6
    muli r3, r3, 7
    addik r4, r0, 48
digit:
    addik r6, r3, -10
    blti r6, emit
    addik r4, r4, 1
    add r3, r6, r0
    bri digit
emit:
    sbi r4, r5, 0
    addik r3, r3, 48
    sbi r3, r5, 0
    addik r4, r0, 10
    sbi r4, r5, 0
halt:
    bri halt

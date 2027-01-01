/* SPDX-License-Identifier: GPL-2.0-or-later */
/* FCMP compares rB against rA. Emit LT, LE, GT, GE as UART digits. */
.global _start
.text
.macro emit op
    fcmp.\op r6, r3, r4
    addik r6, r6, 48
    sbi r6, r5, 0
.endm

.macro compare bits
    addik r4, r0, \bits
    emit lt
    emit le
    emit gt
    emit ge
.endm

_start:
    addik r5, r0, 0x83e01000
    addik r3, r0, 0x4f000000  /* 2^31, GCC's unsigned conversion threshold */
    compare 0x43960000        /* 300 */
    compare 0x50000000        /* 2^32 */
    compare 0x4f000000        /* 2^31 */
    addik r6, r0, 10
    sbi r6, r5, 0
    bri 0

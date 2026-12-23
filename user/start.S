    .section .text.start,"ax"
    .globl _start
_start:
    call main
    tail exit

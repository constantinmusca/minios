    .section .text.boot, "ax"
    .globl _start
    .type _start, @function
_start:
    la sp, __stack_top

    # Clear aligned 8-byte words, skipping an empty BSS.
    la t0, __bss_start
    la t1, __bss_end
.Lclear:
    bgeu t0, t1, .Lready
    sd zero, 0(t0)
    addi t0, t0, 8
    j .Lclear

.Lready:
    # Direct mode: all supervisor traps enter at the same aligned address.
    csrw sscratch, zero
    la t0, trap_entry
    csrw stvec, t0
    call kmain
.Lhalt:
    wfi
    j .Lhalt
    .size _start, . - _start

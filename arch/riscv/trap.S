    .section .text, "ax"
    .balign 4
    .globl trap_entry
    .type trap_entry, @function
trap_entry:
    # Reserve one slot per integer register on the current kernel stack.
    # x0 is constant. Save t0 before using it to recover the original sp.
    addi sp, sp, -256
    sd t0, 40(sp)
    addi t0, sp, 256
    sd t0, 16(sp)
    sd ra, 8(sp)
    sd gp, 24(sp)
    sd tp, 32(sp)
    sd t1, 48(sp)
    sd t2, 56(sp)
    sd s0, 64(sp)
    sd s1, 72(sp)
    sd a0, 80(sp)
    sd a1, 88(sp)
    sd a2, 96(sp)
    sd a3, 104(sp)
    sd a4, 112(sp)
    sd a5, 120(sp)
    sd a6, 128(sp)
    sd a7, 136(sp)
    sd s2, 144(sp)
    sd s3, 152(sp)
    sd s4, 160(sp)
    sd s5, 168(sp)
    sd s6, 176(sp)
    sd s7, 184(sp)
    sd s8, 192(sp)
    sd s9, 200(sp)
    sd s10, 208(sp)
    sd s11, 216(sp)
    sd t3, 224(sp)
    sd t4, 232(sp)
    sd t5, 240(sp)
    sd t6, 248(sp)

    # All traps are fatal for now. Pass the hardware report to C.
    csrr a0, scause
    csrr a1, sepc
    csrr a2, stval
    call trap_handler
.Lhalt:
    wfi
    j .Lhalt
    .size trap_entry, . - trap_entry

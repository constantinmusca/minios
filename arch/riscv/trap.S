    .section .text, "ax"
    .equ SPP, 0x100
    .equ SPIE, 0x20

    # One 8-byte slot per register. Slot x0 holds sepc on user traps.
    .macro save_regs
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

    .endm

    .macro restore_regs
    ld ra, 8(sp)
    ld gp, 24(sp)
    ld tp, 32(sp)
    ld t1, 48(sp)
    ld t2, 56(sp)
    ld s0, 64(sp)
    ld s1, 72(sp)
    ld a0, 80(sp)
    ld a1, 88(sp)
    ld a2, 96(sp)
    ld a3, 104(sp)
    ld a4, 112(sp)
    ld a5, 120(sp)
    ld a6, 128(sp)
    ld a7, 136(sp)
    ld s2, 144(sp)
    ld s3, 152(sp)
    ld s4, 160(sp)
    ld s5, 168(sp)
    ld s6, 176(sp)
    ld s7, 184(sp)
    ld s8, 192(sp)
    ld s9, 200(sp)
    ld s10, 208(sp)
    ld s11, 216(sp)
    ld t3, 224(sp)
    ld t4, 232(sp)
    ld t5, 240(sp)
    ld t6, 248(sp)
    ld t0, 40(sp)
    ld sp, 16(sp)
    .endm

    .globl user_enter
    .type user_enter, @function
user_enter:
    # a0 points just past the process kernel stack. The top two frames
    # hold the supervisor continuation and the initial user registers.
    csrci sstatus, 2
    mv t1, sp
    mv sp, a0
    save_regs
    sd t1, 16(sp)                # restore the original caller stack on exit
    csrw sscratch, sp
    addi sp, sp, -256
    ld t0, 0(sp)
    csrw sepc, t0
    li t0, SPP
    csrc sstatus, t0
    li t0, SPIE
    csrs sstatus, t0
    restore_regs
    sret
    .size user_enter, . - user_enter

    .balign 4
    .globl trap_entry
    .type trap_entry, @function
trap_entry:
    # sscratch is zero in S mode and the saved kernel sp in U mode.
    # Swap before touching memory, even if the user sp is invalid.
    csrrw sp, sscratch, sp
    bnez sp, .Luser
    csrrw sp, sscratch, sp
    save_regs
    j .Ldispatch
.Luser:
    save_regs
    csrrw t0, sscratch, zero
    sd t0, 16(sp)                # replace slot x2 with the actual user sp

    csrr t0, sepc
    sd t0, 0(sp)
.Ldispatch:
    csrr a0, scause
    csrr a1, sepc
    csrr a2, stval
    csrr a3, sstatus
    mv a4, sp                    # saved x0..x31 slots for syscall arguments/results
    call trap_handler
    bnez a0, .Lfinish_user

    # A timer can interrupt either mode. Re-arm the stack swap only for U.
    csrr t0, sstatus
    andi t0, t0, SPP
    bnez t0, .Lresume
    ld t0, 0(sp)                 # syscall dispatch may advance the user PC
    csrw sepc, t0
    addi t0, sp, 256
    csrw sscratch, t0
.Lresume:
    restore_regs
    sret

.Lfinish_user:
    # Return the exit status from the user frame to the saved shell frame.
    ld t0, 80(sp)                # user a0
    addi sp, sp, 256
    sd t0, 80(sp)                # kernel a0, restored by .Lresume
    ld t0, 8(sp)                 # saved kernel ra
    csrw sepc, t0
    li t0, SPP | SPIE
    csrs sstatus, t0
    j .Lresume
    .size trap_entry, . - trap_entry

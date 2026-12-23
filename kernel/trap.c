#include "syscall.h"
#include "process.h"
#include "pages.h"
#include "sync.h"
#include "timer.h"
#include "uart.h"

#define SUPERVISOR_TIMER_INTERRUPT ((1ULL << 63) | 5)

#define SSTATUS_SPP (1UL << 8)

enum { REG_A0 = 10, REG_A1 = 11, REG_A2 = 12, REG_A7 = 17 };

static int user_syscall(uint64_t *regs, uint64_t pc)
{
    switch (regs[REG_A7]) {
    case SYS_SPAWN:
    case SYS_DEMO:
        regs[REG_A0] = process_spawn(regs[REG_A0], regs[REG_A1], regs[REG_A7] == SYS_DEMO);
        break;
    case SYS_WAIT:
        regs[REG_A0] = process_join(regs[REG_A0]);
        break;
    case SYS_KILL:
        regs[REG_A0] = process_kill(regs[REG_A0]);
        break;
    case SYS_PS:
        regs[REG_A0] = process_info(regs[REG_A0], regs[REG_A1]);
        break;
    case SYS_LIST:
        regs[REG_A0] = fs_list(process_current(), regs[REG_A0], regs[REG_A1], regs[REG_A2]);
        break;
    case SYS_MEM:
        regs[REG_A0] = pages_free_count();
        break;
    case SYS_ALLOC:
        regs[REG_A0] = vm_alloc_user(&process_current()->space);
        break;
    case SYS_FREE:
        regs[REG_A0] = vm_free_user(&process_current()->space);
        break;
    case SYS_OPEN:
        regs[REG_A0] = fs_open(process_current(), regs[REG_A0], regs[REG_A1]);
        break;
    case SYS_READ:
        regs[REG_A0] = fs_read(process_current(), regs[REG_A0], regs[REG_A1], regs[REG_A2]);
        break;
    case SYS_WRITE:
        regs[REG_A0] = fs_write(process_current(), regs[REG_A0], regs[REG_A1], regs[REG_A2]);
        break;
    case SYS_CLOSE:
        regs[REG_A0] = fs_close(process_current(), regs[REG_A0]);
        break;
    case SYS_PUTCHAR:
        regs[REG_A0] &= 0xff;
        if (regs[REG_A0] == '\n')
            uart_putc('\r');
        uart_putc(regs[REG_A0]);
        break;
    case SYS_GETCHAR:
        regs[REG_A0] = process_current()->detached ? -1 : (unsigned char)uart_getc();
        break;
    case SYS_DEMO_INCREMENT:
        regs[REG_A0] = process_current()->detached ? -1 : counter_increment(regs[REG_A0] != 0);
        break;
    case SYS_TICKS:
        regs[REG_A0] = timer_ticks();
        break;
    case SYS_YIELD:
        regs[REG_A0] = 0;
        regs[0] = pc + 4;
        process_yield();
        return 0;
    case SYS_EXIT:
        regs[REG_A0] &= 0xff;
        return 1;
    default:
        regs[REG_A0] = -1;
        break;
    }

    // ECALL is always four bytes, even with compressed instructions enabled.
    regs[0] = pc + 4; // User frame slot zero holds the return PC.
    return 0;
}

// Return one to unwind a finished user program, zero to resume execution.
int trap_handler(uint64_t cause, uint64_t pc, uint64_t value, uint64_t status,
                 uint64_t *regs)
{
    if (cause == ((1ULL << 63) | 9)) {
        uart_interrupt();
        return 0;
    }
    if (cause == SUPERVISOR_TIMER_INTERRUPT) {
        timer_interrupt();
        // SPP records the interrupted mode. Never switch out a kernel operation.
        if (!(status & SSTATUS_SPP))
            process_tick();
        return 0;
    }

    if (!(status & SSTATUS_SPP) && !(cause >> 63)) {
        if (cause == 8) // Environment call from User mode
            return user_syscall(regs, pc);

        regs[REG_A0] = -1;
        if (cause == 12 || cause == 13 || cause == 15) {
            uart_puts(cause == 12 ? "instruction" : cause == 13 ? "load" : "store");
            uart_puts(" page fault at ");
            uart_hex(value);
            uart_puts(" pc ");
            uart_hex(pc);
            uart_puts("\n");
        } else if (cause == 3) {
            uart_puts("user breakpoint: completed\n");
        } else {
            if (cause == 2)
                uart_puts("user fault: illegal instruction");
            else {
                uart_puts("user fault: cause ");
                uart_hex(cause);
            }
            uart_puts(" at ");
            uart_hex(pc);
            uart_puts("\n");
        }
        return 1;
    }

    uart_puts("Fatal supervisor trap\nscause = ");
    uart_hex(cause);
    uart_puts("\nsepc   = ");
    uart_hex(pc);
    uart_puts("\nstval  = ");
    uart_hex(value);
    uart_puts("\nHalted\n");

    for (;;)
        __asm__ volatile ("wfi");
}

#include "timer.h"
#include "uart.h"

#define SUPERVISOR_TIMER_INTERRUPT ((1ULL << 63) | 5)

#define SSTATUS_SPP (1UL << 8)

// Return one to unwind a finished user program, zero to resume execution.
int trap_handler(uint64_t cause, uint64_t pc, uint64_t value, uint64_t status)
{
    if (cause == SUPERVISOR_TIMER_INTERRUPT) {
        timer_interrupt();
        return 0;
    }

    if (!(status & SSTATUS_SPP) && !(cause >> 63)) {
        if (cause == 3) {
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

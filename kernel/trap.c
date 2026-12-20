#include "timer.h"
#include "uart.h"

#define SUPERVISOR_TIMER_INTERRUPT ((1ULL << 63) | 5)

void trap_handler(uint64_t cause, uint64_t pc, uint64_t value)
{
    if (cause == SUPERVISOR_TIMER_INTERRUPT) {
        timer_interrupt();
        return;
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

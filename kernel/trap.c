#include "uart.h"

_Noreturn void trap_handler(uint64_t cause, uint64_t pc, uint64_t value)
{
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

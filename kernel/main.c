#include "uart.h"

void kmain(void)
{
    uart_puts("K\n");
#ifdef TEST_BREAKPOINT
    __asm__ volatile ("ebreak");
#endif
    for (;;)
        __asm__ volatile ("wfi");
}

#include "timer.h"
#include "uart.h"

void kmain(void)
{
    uart_puts("K\n");
#ifdef TEST_BREAKPOINT
    __asm__ volatile ("ebreak");
#endif
#ifdef TEST_PAGES
    extern void test_pages(void);
    test_pages();
#endif
    timer_start();
    uint64_t last = 0;
    for (;;) {
        uint64_t current = timer_ticks();
        if (current != last) {
            uart_puts("ticks = ");
            uart_hex(current);
            uart_puts("\n");
            last = current;
        }
        __asm__ volatile ("wfi");
    }
}

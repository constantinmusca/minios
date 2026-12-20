#include "shell.h"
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
    shell_run();
}

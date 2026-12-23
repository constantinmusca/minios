#include "shell.h"
#include "fs.h"
#include "vm.h"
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
    vm_init();
    fs_init();
    uart_init();
    timer_start();
#ifdef TEST_PAGES
    extern void test_processes(void);
    test_processes();
#endif
    shell_run();
}

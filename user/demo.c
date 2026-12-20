#include "user.h"
#include "lib.h"

void user_demo(void)
{
    // Keep the snapshot on the user stack across at least one timer trap.
    volatile uint64_t start = ticks();
    while (ticks() == start) {
    }
    __asm__ volatile ("ebreak");
}

static void print_number(uint64_t n)
{
    if (n >= 10)
        print_number(n / 10);
    putchar('0' + n % 10);
}

void user_hello(void)
{
    // Exercise the error path before issuing a valid call.
    if (user_call(999, 42) != -1)
        exit(1);

    const char *message = "Hello from user space!\nticks = ";
    while (*message)
        putchar(*message++);
    print_number(ticks());
    putchar('\n');
    exit(7);
}

void user_fault(void)
{
    __asm__ volatile ("csrr zero, sstatus");
    // Reaching this breakpoint would mean the privilege check failed.
    __asm__ volatile ("ebreak");
}

#include "user.h"
#include "timer.h"

void user_demo(void)
{
    // Until system calls exist, this plain memory read shares the kernel image.
    // Keep the snapshot on the user stack across at least one timer trap.
    volatile uint64_t start = timer_ticks();
    while (timer_ticks() == start) {
    }
    __asm__ volatile ("ebreak");
}

void user_fault(void)
{
    __asm__ volatile ("csrr zero, sstatus");
    // Reaching this breakpoint would mean the privilege check failed.
    __asm__ volatile ("ebreak");
}

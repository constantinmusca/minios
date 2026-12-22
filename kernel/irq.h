#pragma once
#include <stdint.h>

// Single hart: preserve SIE across nested critical sections.
static inline uintptr_t irq_save(void)
{
    uintptr_t status;
    __asm__ volatile ("csrrci %0, sstatus, 2" : "=r"(status) :: "memory");
    return status;
}

static inline void irq_restore(uintptr_t status)
{
    if (status & 2)
        __asm__ volatile ("csrsi sstatus, 2" ::: "memory");
}

// With SIE masked, a locally enabled pending IRQ still wakes WFI. Restore
// SIE afterwards to dispatch it without a check-to-sleep race.
static inline void irq_wait(void)
{
    __asm__ volatile ("wfi" ::: "memory");
}

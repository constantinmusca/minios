#include "timer.h"

// QEMU virt exposes a 10 MHz time counter, independent of CPU speed.
#define TIMEBASE_HZ 10000000UL
#define TICKS_PER_SECOND 10
#define SBI_EXT_TIME 0x54494d45UL

// One hart writes in the interrupt handler and reads in the main loop.
// An aligned RV64 load takes a single snapshot.
static volatile uint64_t ticks;

static void schedule_next(void)
{
    uint64_t now;
    __asm__ volatile ("rdtime %0" : "=r"(now));

    // SBI TIME function 0 takes an absolute deadline and clears pending STIP.
    register unsigned long deadline __asm__("a0") = now + TIMEBASE_HZ / TICKS_PER_SECOND;
    register unsigned long result __asm__("a1");
    register unsigned long function __asm__("a6") = 0;
    register unsigned long extension __asm__("a7") = SBI_EXT_TIME;
    __asm__ volatile ("ecall" : "+r"(deadline), "=r"(result)
                      : "r"(function), "r"(extension) : "memory");
}

void timer_start(void)
{
    // boot.S has installed stvec. Arm the timer before enabling interrupts.
    schedule_next();
    __asm__ volatile ("csrs sie, %0" :: "r"(1UL << 5) : "memory"); // STIE
    __asm__ volatile ("csrsi sstatus, 2" ::: "memory");           // SIE
}

void timer_interrupt(void)
{
    ++ticks;
    schedule_next();
}

uint64_t timer_ticks(void)
{
    return ticks;
}

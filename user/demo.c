#include "user.h"
#include "lib.h"
#include "syscall.h"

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

// These symbols name virtual addresses selected by the linker.
extern volatile uint64_t __user_data[], __user_guard[];
extern volatile unsigned char __user_text[], __kernel_text[];

void user_data(void)
{
    if (__user_data[0] != 0)
        exit(1);
    __user_data[0] = 1234;
    exit(__user_data[0] == 1234 ? 0 : 2);
}

void user_write_code(void)
{
    __user_text[0] = 0;
    exit(1);
}

void user_read_kernel(void)
{
    (void)__kernel_text[0];
    exit(1);
}

void user_unmapped(void)
{
    (void)__user_guard[0];
    exit(1);
}

// The process test seeds word 1 through each page's supervisor mapping.
// All instances write the same virtual address from User mode.
void user_store(void)
{
    __user_data[0] = __user_data[1] + 100;
    exit(0);
}

// Different starting values make a swapped or shared stack observable.
static void alternate(char letter, unsigned start)
{
    volatile unsigned counter = start;
    for (unsigned i = 0; i < 3; ++i) {
        putchar(letter);
        ++counter;
        yield();
        if (counter != start + i + 1)
            exit(1);
    }
    if (letter == 'B')
        yield(); // A has exited. B must still be scheduled again.
    exit(counter);
}

void user_a(void)
{
    alternate('A', 10);
}

void user_b(void)
{
    alternate('B', 20);
}

// No system calls inside the loop. Only the scheduler can give the other
// instance a turn and set this process's private stop flag.
void user_count(void)
{
    while (!__user_data[1])
        ++__user_data[0];
    exit(0);
}

void user_reader(void)
{
    exit(getchar());
}

void user_increment(void)
{
    exit(user_call(SYS_DEMO_INCREMENT, __user_data[0]));
}

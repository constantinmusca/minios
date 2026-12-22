#include "lib.h"
#include "syscall.h"

long user_call(long number, long argument)
{
    register long a0 __asm__("a0") = argument;
    register long a7 __asm__("a7") = number;
    __asm__ volatile ("ecall" : "+r"(a0) : "r"(a7) : "memory");
    return a0;
}

int putchar(int c)
{
    return user_call(SYS_PUTCHAR, c);
}

uint64_t ticks(void)
{
    return user_call(SYS_TICKS, 0);
}

_Noreturn void exit(int status)
{
    user_call(SYS_EXIT, status);
    __builtin_unreachable();
}

void yield(void)
{
    user_call(SYS_YIELD, 0);
}

int getchar(void)
{
    return user_call(SYS_GETCHAR, 0);
}

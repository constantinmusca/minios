#include "lib.h"

static long call3(long number, long argument, long second, long third)
{
    register long a0 __asm__("a0") = argument;
    register long a1 __asm__("a1") = second;
    register long a2 __asm__("a2") = third;
    register long a7 __asm__("a7") = number;
    __asm__ volatile ("ecall" : "+r"(a0) : "r"(a7), "r"(a1), "r"(a2) : "memory");
    return a0;
}

long user_call(long number, long argument)
{
    return call3(number, argument, 0, 0);
}

int open(const char *path, int flags)
{
    return call3(SYS_OPEN, (long)path, flags, 0);
}

long read(int fd, void *dst, unsigned long count)
{
    return call3(SYS_READ, fd, (long)dst, count);
}

long write(int fd, const void *src, unsigned long count)
{
    return call3(SYS_WRITE, fd, (long)src, count);
}

int close(int fd)
{
    return user_call(SYS_CLOSE, fd);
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

long spawn(const char *path, int background)
{
    return call3(SYS_SPAWN, (long)path, background, 0);
}

long wait(long pid) { return user_call(SYS_WAIT, pid); }
long kill(long pid) { return user_call(SYS_KILL, pid); }
long mem(void) { return user_call(SYS_MEM, 0); }
long alloc_page(void) { return user_call(SYS_ALLOC, 0); }
long free_page(void) { return user_call(SYS_FREE, 0); }

long ps(unsigned index, struct process_info *info)
{
    return call3(SYS_PS, index, (long)info, 0);
}

long list(const char *path, unsigned index, char name[NAME_CAP])
{
    return call3(SYS_LIST, (long)path, index, (long)name);
}

void print(const char *s)
{
    while (*s)
        putchar(*s++);
}

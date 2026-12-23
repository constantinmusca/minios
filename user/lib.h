#pragma once

#include <stdint.h>
#include "syscall.h"

long user_call(long number, long argument);
int getchar(void);
int putchar(int c);
uint64_t ticks(void);
_Noreturn void exit(int status);
void yield(void);

int open(const char *path, int flags);
long read(int fd, void *dst, unsigned long count);
long write(int fd, const void *src, unsigned long count);
int close(int fd);

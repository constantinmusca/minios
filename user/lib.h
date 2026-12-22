#pragma once

#include <stdint.h>

long user_call(long number, long argument);
int getchar(void);
int putchar(int c);
uint64_t ticks(void);
_Noreturn void exit(int status);
void yield(void);

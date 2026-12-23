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

long spawn(const char *path, int background);
long wait(long pid);
long kill(long pid);
long ps(unsigned index, struct process_info *info);
long list(const char *path, unsigned index, char name[NAME_CAP]);
long mem(void);
long alloc_page(void);
long free_page(void);
void print(const char *s);

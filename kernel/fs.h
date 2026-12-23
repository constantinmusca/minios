#pragma once

#include <stdint.h>
#include <stddef.h>

void fs_init(void);
const uint8_t *fs_image(const char *path, size_t *size);

enum { FD_LIMIT = 8 };
struct descriptor {
    struct file *file;
    unsigned offset;
};

struct process;
long fs_list(struct process *p, uintptr_t path, unsigned long index, uintptr_t dst);
long fs_open(struct process *p, uintptr_t path, unsigned long flags);
long fs_read(struct process *p, unsigned long fd, uintptr_t dst, unsigned long count);
long fs_write(struct process *p, unsigned long fd, uintptr_t src, unsigned long count);
long fs_close(struct process *p, unsigned long fd);
void fs_close_all(struct process *p);

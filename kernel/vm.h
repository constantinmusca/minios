#pragma once

#include <stdbool.h>
#include <stdint.h>

struct address_space {
    uint64_t *root;
    uint64_t *data;
    void *stack;
};

void vm_init(void);
bool vm_create(struct address_space *space);
void vm_activate(const struct address_space *space);
void vm_kernel(void);
void vm_destroy(struct address_space *space);

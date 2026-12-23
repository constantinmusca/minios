#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct address_space {
    uint64_t *root;
    uint64_t *data;
    void *stack;
};

void vm_init(void);
bool vm_create(struct address_space *space);
bool vm_create_image(struct address_space *space);
bool vm_image_page(struct address_space *space, uintptr_t va, bool writable,
                   bool executable, size_t offset, const uint8_t *src, size_t count);
long vm_alloc_user(struct address_space *space);
long vm_free_user(struct address_space *space);
void vm_activate(const struct address_space *space);
void vm_kernel(void);
void vm_destroy(struct address_space *space);

bool vm_copy(const struct address_space *space, uintptr_t user, uint8_t *kernel_buf,
             unsigned count, bool to_user);
bool vm_copy_path(const struct address_space *space, char *dst, uintptr_t src, unsigned limit);

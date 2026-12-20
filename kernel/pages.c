#include "pages.h"
#include <stdint.h>

extern uint8_t __pages_start[PAGE_COUNT * PAGE_SIZE];

// Boot clears this bitmap with .bss. A set bit means the page is in use.
static uint8_t used[PAGE_COUNT / 8];
static size_t available = PAGE_COUNT;

void *page_alloc(void)
{
    for (size_t i = 0; i < PAGE_COUNT; ++i) {
        uint8_t mask = 1u << (i % 8);
        if (used[i / 8] & mask)
            continue;

        used[i / 8] |= mask;
        --available;
        return &__pages_start[i * PAGE_SIZE];
    }
    return NULL;
}

bool page_free(void *page)
{
    uintptr_t address = (uintptr_t)page;
    uintptr_t base = (uintptr_t)__pages_start;
    if (address < base || address - base >= sizeof __pages_start ||
        (address - base) % PAGE_SIZE != 0)
        return false;

    size_t i = (address - base) / PAGE_SIZE;
    uint8_t mask = 1u << (i % 8);
    if (!(used[i / 8] & mask))
        return false;

    used[i / 8] &= ~mask;
    ++available;
    return true;
}

size_t pages_free_count(void)
{
    return available;
}

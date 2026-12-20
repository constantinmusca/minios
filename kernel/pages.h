#pragma once

#include <stdbool.h>
#include <stddef.h>

enum { PAGE_SIZE = 4096, PAGE_COUNT = 256 };

// Single-core kernel callers only. Allocated pages retain their contents.
void *page_alloc(void);
bool page_free(void *page);
size_t pages_free_count(void);

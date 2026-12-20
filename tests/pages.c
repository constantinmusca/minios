#include "pages.h"
#include "uart.h"

extern uint8_t __pages_start[], __pages_end[];

static void check(bool passed, const char *expression)
{
    if (!passed) {
        uart_puts("Page test failed: ");
        uart_puts(expression);
        uart_puts("\n");
        for (;;)
            __asm__ volatile ("wfi");
    }
}

#define CHECK(expr) check((expr), #expr)

void test_pages(void)
{
    uintptr_t base = (uintptr_t)__pages_start;
    uintptr_t end = (uintptr_t)__pages_end;
    CHECK(base % PAGE_SIZE == 0);
    CHECK(end - base == 1024 * 1024);
    CHECK(pages_free_count() == 256);

    void *pages[PAGE_COUNT];
    for (size_t i = 0; i < PAGE_COUNT; ++i) {
        pages[i] = page_alloc();
        CHECK((uintptr_t)pages[i] == base + i * PAGE_SIZE);
        CHECK(pages_free_count() == PAGE_COUNT - i - 1);
        volatile uint8_t *bytes = pages[i];
        bytes[0] = i;
        bytes[PAGE_SIZE - 1] = 255 - i;
    }
    CHECK(page_alloc() == NULL);
    CHECK(!page_free((void *)(base - PAGE_SIZE)));
    CHECK(!page_free((void *)end));
    CHECK(!page_free((void *)(base + 1)));
    CHECK(pages_free_count() == 0);

    CHECK(page_free(pages[127]));
    CHECK(pages_free_count() == 1);
    CHECK(page_alloc() == pages[127]);
    CHECK(pages_free_count() == 0);

    for (size_t i = 0; i < PAGE_COUNT; ++i) {
        volatile uint8_t *bytes = pages[i];
        CHECK(bytes[0] == i);
        CHECK(bytes[PAGE_SIZE - 1] == 255 - i);
        CHECK(page_free(pages[i]));
    }
    CHECK(pages_free_count() == 256);
    CHECK(!page_free(pages[0]));
    CHECK(pages_free_count() == 256);
    uart_puts("Page tests passed\n");
}

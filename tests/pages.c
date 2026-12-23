#include "pages.h"
#include "process.h"
#include "user.h"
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

void test_processes(void)
{
    size_t baseline = pages_free_count();
    void *held[PAGE_COUNT];
    size_t count = 0;
    // Leave enough memory for only a partial translation tree.
    while (pages_free_count() > 6) {
        held[count] = page_alloc();
        CHECK(held[count] != NULL);
        ++count;
    }
    CHECK(!process_create(user_store));
    CHECK(pages_free_count() == 6);
    // Allow one complete process but only a partial second address space.
    while (pages_free_count() < 14)
        CHECK(page_free(held[--count]));
    long results[2];
    CHECK(!process_pair(user_a, user_b, results));
    CHECK(pages_free_count() == 14);
    while (count)
        CHECK(page_free(held[--count]));

    uint64_t last_pid = 0;
    for (unsigned round = 0; round < 2; ++round) {
        struct process *slots[PROCESS_LIMIT];
        for (unsigned i = 0; i < PROCESS_LIMIT; ++i) {
            struct process *p = slots[i] = process_create(user_store);
            CHECK(p && p->state == READY && p->pid > last_pid);
            last_pid = p->pid;
            CHECK(p->space.data[0] == 0);
            p->space.data[1] = p->pid;
            CHECK(!process_reap(p));
        }
        size_t full = pages_free_count();
        CHECK(full > 0 && !process_create(user_store));
        CHECK(pages_free_count() == full);

        for (unsigned i = 0; i < PROCESS_LIMIT; ++i) {
            struct process *p = slots[i];
            CHECK(process_run(p));
            CHECK(p->state == EXITED && p->exit_status == 0);
            CHECK(!process_run(p));
        }
        // Keep every address space alive until all writers have finished.
        for (unsigned i = 0; i < PROCESS_LIMIT; ++i) {
            struct process *p = slots[i];
            CHECK(p->space.data[0] == p->pid + 100);
            CHECK(process_reap(p));
            CHECK(!process_reap(p));
        }
        CHECK(pages_free_count() == baseline);
    }
    // Exercise a full round with more than two runnable slots.
    struct process *a = process_create(user_a);
    struct process *b = process_create(user_b);
    struct process *c = process_create(user_b);
    CHECK(a && b && c);
    schedule();
    CHECK(a->exit_status == 13 && b->exit_status == 23 && c->exit_status == 23);
    CHECK(process_reap(a) && process_reap(b) && process_reap(c));
    CHECK(pages_free_count() == baseline);
    // The writer intentionally exits with its file open. Check before reaping
    // so clearing a reused slot cannot hide a missing close-on-exit.
    struct process *writer = process_create(user_save);
    CHECK(writer && process_run(writer));
    CHECK(writer->state == EXITED && writer->exit_status == 0);
    for (unsigned fd = 0; fd < FD_LIMIT; ++fd)
        CHECK(!writer->fds[fd].file);
    CHECK(process_reap(writer));
    CHECK(pages_free_count() == baseline);

    CHECK(process_create_pair(user_reader, user_reader, &a, &b));
    CHECK(schedule_round());
    CHECK(a->state == BLOCKED && b->state == BLOCKED);
    uart_puts("\nReaders blocked\n");
    schedule();
    CHECK(a->exit_status == 'X' && b->exit_status == 'Y');
    CHECK(a->wakeups == 1 && b->wakeups == 1);
    CHECK(process_reap(a) && process_reap(b));
    CHECK(pages_free_count() == baseline);
    uart_puts("Process tests passed\n");
}

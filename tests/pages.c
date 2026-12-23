#include "pages.h"
#include "sync.h"
#include "elf.h"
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

static void reject_image(const uint8_t *image, size_t size)
{
    size_t before = pages_free_count();
    CHECK(!process_create_elf(image, size));
    CHECK(pages_free_count() == before);
}

// Inspect Sv39 leaves while the test kernel is still using its own root.
static unsigned user_permissions(const struct process *p, uintptr_t va)
{
    const uint64_t *table = p->space.root;
    for (int level = 2; level >= 0; --level) {
        uint64_t entry = table[(va >> (12 + 9 * level)) & 511];
        if (!(entry & 1))
            return 0;
        if (!level)
            return entry & 0x1e; // U, X, W, R
        CHECK(!(entry & 0xe));
        table = (const uint64_t *)(entry >> 10 << 12);
    }
    return 0;
}

static void test_elf(void)
{
    size_t size;
    const uint8_t *image = fs_image("/bin/hello", &size);
    CHECK(image && size >= sizeof(struct elf_header));
    const struct elf_header *h = (const struct elf_header *)image;
    const struct elf_segment *ph = (const struct elf_segment *)(image + h->phoff);
    CHECK(h->phnum == 3 && ph[0].filesz > 0);
    reject_image(image, sizeof(*h) - 1);
    reject_image(image, h->phoff + h->phnum * sizeof(*ph) - 1);
    reject_image(image, ph[0].offset + ph[0].filesz - 1);

    // Mutate an aligned copy, leaving the installed executable untouched.
    static _Alignas(8) uint8_t bad[32768];
    CHECK(size <= sizeof bad);
    for (size_t i = 0; i < size; ++i)
        bad[i] = image[i];
    struct elf_header *header = (struct elf_header *)bad;
    struct elf_segment *segments = (struct elf_segment *)(bad + h->phoff);
    header->machine = 0;
    reject_image(bad, size);
    header->machine = h->machine;
    header->phoff = UINT64_MAX - 7;
    reject_image(bad, size);
    header->phoff = h->phoff;
    header->entry = ph[2].va;
    reject_image(bad, size);
    header->entry = h->entry;
    segments[0].flags = 7;
    reject_image(bad, size);
    segments[0].flags = ph[0].flags;
    segments[1].va = ph[0].va;
    reject_image(bad, size);
    segments[1].va = ph[1].va;
    segments[2].offset = UINT64_MAX - 4095;
    reject_image(bad, size);
    segments[2].offset = ph[2].offset;
    segments[2].memsz = ph[2].filesz - 1;
    reject_image(bad, size);
    segments[2].memsz = UINT64_MAX;
    reject_image(bad, size);
    segments[2].memsz = ph[2].memsz;
    segments[2].va = 0x80200000;
    reject_image(bad, size);

    size_t baseline = pages_free_count();
    struct process *p = process_create_elf(image, size);
    CHECK(p && p->trap_frame->pc == h->entry && !(p->trap_frame->sp & 15));
    enum { USER = 16, EXEC = 8, WRITE = 4, READ = 2 };
    CHECK(user_permissions(p, ph[0].va) == (USER | READ | EXEC));
    CHECK(user_permissions(p, ph[1].va) == (USER | READ));
    CHECK(user_permissions(p, ph[2].va) == (USER | READ | WRITE));
    CHECK(user_permissions(p, p->trap_frame->sp - 1) == (USER | READ | WRITE));
    CHECK(!user_permissions(p, p->trap_frame->sp - PAGE_SIZE - 1));
    CHECK(!user_permissions(p, (uintptr_t)user_demo));
    size_t cost = baseline - pages_free_count();
    CHECK(process_wait(p) == 0 && pages_free_count() == baseline);

    // A detached child must be reaped by the scheduler with no wait call.
    CHECK(process_launch("/bin/hello", true) > 0);
    schedule();
    CHECK(pages_free_count() == baseline);

    // Exercise every allocation failure, including the final BSS page.
    void *held[PAGE_COUNT];
    size_t count = 0;
    while (pages_free_count()) {
        held[count++] = page_alloc();
        CHECK(held[count - 1]);
    }
    for (size_t i = 0; i < cost; ++i) {
        reject_image(image, size);
        CHECK(page_free(held[--count]));
    }
    while (count)
        CHECK(page_free(held[--count]));
    CHECK(pages_free_count() == baseline);
    // The full process-table test immediately below catches leaked slots.
    uart_puts("ELF tests passed\n");
}

// Each worker has a private counter and stop flag at the same user addresses.
// Inspect them through their physical mappings between scheduler rounds.
static void preempt_demo(void)
{
    struct process *a, *b;
    if (!process_create_pair(user_count, user_count, &a, &b)) {
        uart_puts("cannot create process pair\n");
        return;
    }
    for (unsigned round = 0; round < 3; ++round) {
        if (round == 2)
            a->space.data[1] = 1;
        schedule_round();
        uart_puts(a->state == EXITED ? "A exited" : "A ready");
        uart_puts("  A = ");
        uart_decimal(a->space.data[0]);
        uart_puts("  B = ");
        uart_decimal(b->space.data[0]);
        uart_puts("\n");
    }
    b->space.data[1] = 1;
    schedule();
    uart_puts(a->exit_status || b->exit_status ? "worker failed\n" : "B exited\n");
    process_reap(a);
    process_reap(b);
}

static void sync_demo(void)
{
    for (unsigned locked = 0; locked <= 1; ++locked) {
        struct process *a, *b;
        if (!process_create_pair(user_increment, user_increment, &a, &b)) {
            uart_puts("cannot create process pair\n");
            return;
        }
        counter_reset();
        a->space.data[0] = b->space.data[0] = locked;
        schedule();
        uart_puts(locked ? "semaphore = " : "unlocked = ");
        uart_decimal(counter_value());
        uart_puts(" of 2, wakeups = ");
        uart_decimal(a->wakeups + b->wakeups);
        uart_puts("\n");
        process_reap(a);
        process_reap(b);
    }
}

static void read_demo(void)
{
    struct process *worker, *reader;
    if (!process_create_pair(user_count, user_reader, &worker, &reader)) {
        uart_puts("cannot create process pair\n");
        return;
    }
    // A byte sent with the command can arrive during the first worker slice.
    schedule_round();
    if (reader->state == BLOCKED) {
        uart_puts("counter = ");
        uart_decimal(worker->space.data[0]);
        uart_puts("\nreader blocked, type one key\n");
    }
    while (reader->state != EXITED)
        schedule_round();
    worker->space.data[1] = 1;
    schedule();
    uart_puts("byte = ");
    uart_decimal(reader->exit_status);
    uart_puts(", wakeups = ");
    uart_decimal(reader->wakeups);
    uart_puts(", counter = ");
    uart_decimal(worker->space.data[0]);
    uart_puts("\n");
    process_reap(worker);
    process_reap(reader);
}

void test_processes(void)
{
    test_elf();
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
    CHECK(process_pair(user_a, user_b, results));
    CHECK(results[0] == 13 && results[1] == 23);
    uart_puts("\n");
    sync_demo();
    preempt_demo();
    read_demo();
    read_demo();
    CHECK(pages_free_count() == baseline);
    uart_puts("Process tests passed\n");
}

#include "shell.h"
#include "sync.h"
#include "process.h"
#include "user.h"
#include "pages.h"
#include "timer.h"
#include "uart.h"

static bool equal(const char *a, const char *b)
{
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static void report_status(long status)
{
    if (status >= 0) {
        uart_puts("exit status = ");
        uart_decimal(status);
        uart_puts("\n");
    }
}

static void run_program(void (*entry)(void))
{
    report_status(user_run(entry));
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

static void execute(const char *line)
{
    static void *held;

    if (!*line)
        return;

    if (equal(line, "help")) {
        uart_puts("help  ticks  mem  alloc  free  user  fault  hello  data  writecode  kernel  unmapped  coop  preempt  sync  read  save  cat  fscheck\n");
    } else if (equal(line, "save")) {
        run_program(user_save);
    } else if (equal(line, "cat")) {
        if (user_run(user_cat) == 1)
            uart_puts("/home/note not found\n");
    } else if (equal(line, "fscheck")) {
        run_program(user_fscheck);
    } else if (equal(line, "sync")) {
        sync_demo();
    } else if (equal(line, "read")) {
        read_demo();
    } else if (equal(line, "preempt")) {
        preempt_demo();
    } else if (equal(line, "coop")) {
        long results[2];
        if (!process_pair(user_a, user_b, results)) {
            uart_puts("cannot create process pair\n");
            return;
        }
        uart_puts("\n");
        if (results[0] < 0 || results[1] < 0) {
            uart_puts("process fault\n");
            return;
        }
        uart_puts("A = ");
        uart_decimal(results[0]);
        uart_puts("  B = ");
        uart_decimal(results[1]);
        uart_puts("\n");
    } else if (equal(line, "hello") || line[0] == '/') {
        size_t size;
        const uint8_t *image = fs_image(line[0] == '/' ? line : "/bin/hello", &size);
        if (image)
            report_status(process_wait(process_create_elf(image, size)));
        else
            uart_puts("executable not found\n");
    } else if (equal(line, "data")) {
        run_program(user_data);
    } else if (equal(line, "writecode")) {
        run_program(user_write_code);
    } else if (equal(line, "kernel")) {
        run_program(user_read_kernel);
    } else if (equal(line, "unmapped")) {
        run_program(user_unmapped);
    } else if (equal(line, "user")) {
        user_run(user_demo);
    } else if (equal(line, "fault")) {
        user_run(user_fault);
    } else if (equal(line, "ticks")) {
        uart_decimal(timer_ticks());
        uart_puts("\n");
    } else if (equal(line, "mem")) {
        uart_decimal(pages_free_count());
        uart_puts(" pages free\n");
    } else if (equal(line, "alloc")) {
        if (held) {
            uart_puts("page already held\n");
            return;
        }
        held = page_alloc();
        if (!held) {
            uart_puts("no free pages\n");
            return;
        }
        uart_puts("allocated ");
        uart_hex((uintptr_t)held);
        uart_puts("\n");
    } else if (equal(line, "free")) {
        if (!held) {
            uart_puts("no page held\n");
            return;
        }
        if (!page_free(held)) {
            uart_puts("release failed\n");
            return;
        }
        uart_puts("released ");
        uart_hex((uintptr_t)held);
        uart_puts("\n");
        held = NULL;
    } else {
        uart_puts("unknown command\n");
    }
}

_Noreturn void shell_run(void)
{
    char line[64];
    bool after_cr = false;
    uart_puts("MiniOS ready\n");
    for (;;) {
        uart_puts("mini> ");
        size_t length = 0;
        bool overflow = false;
        for (;;) {
            char c = uart_getc();
            bool skip_lf = after_cr && c == '\n';
            after_cr = c == '\r';
            if (skip_lf)
                continue;
            if (c == '\r' || c == '\n')
                break;
            // Once full, discard the entire command through its terminator.
            if (overflow)
                continue;
            if (c == '\b' || c == 127) {
                if (length) {
                    --length;
                    uart_puts("\b \b");
                }
            } else if (c >= ' ' && c <= '~') {
                if (length == sizeof line - 1) {
                    overflow = true;
                    continue;
                }
                line[length++] = c;
                uart_putc(c);
            }
        }
        uart_puts("\n");
        if (overflow) {
            uart_puts("line too long\n");
        } else {
            line[length] = '\0';
            execute(line);
        }
    }
}

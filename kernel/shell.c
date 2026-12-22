#include "shell.h"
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

static void run_program(void (*entry)(void))
{
    long status = user_run(entry);
    if (status >= 0) {
        uart_puts("exit status = ");
        uart_decimal(status);
        uart_puts("\n");
    }
}

static void execute(const char *line)
{
    static void *held;

    if (!*line)
        return;

    if (equal(line, "help")) {
        uart_puts("help  ticks  mem  alloc  free  user  fault  hello  data  writecode  kernel  unmapped  coop\n");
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
    } else if (equal(line, "hello")) {
        run_program(user_hello);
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

#include "process.h"
#include "pages.h"
#include "user.h"
#include "uart.h"

extern char __user_stack_top[];
extern long user_enter(struct frame *stack_top);

_Static_assert(sizeof(struct frame) == 256, "trap.S frame size");
static struct process table[PROCESS_LIMIT];
static uint64_t next_pid = 1;
static struct process *current;

struct process *process_create(void (*entry)(void))
{
    if (!entry)
        return NULL;
    for (unsigned i = 0; i < PROCESS_LIMIT; ++i) {
        struct process *p = &table[i];
        if (p->state != UNUSED)
            continue;
        p->kernel_stack = page_alloc();
        if (!p->kernel_stack)
            return NULL;
        if (!vm_create(&p->space)) {
            page_free(p->kernel_stack);
            p->kernel_stack = NULL;
            return NULL;
        }

        // A fresh user frame must not expose stale registers from the shell.
        struct frame *top = (struct frame *)((char *)p->kernel_stack + PAGE_SIZE);
        p->context = top - 1;
        p->trap_frame = top - 2;
        volatile uint64_t *words = (uint64_t *)p->trap_frame;
        for (size_t j = 0; j < sizeof(struct frame) / sizeof(*words); ++j)
            words[j] = 0;
        p->trap_frame->pc = (uintptr_t)entry;
        p->trap_frame->sp = (uintptr_t)__user_stack_top;
        p->pid = next_pid++;
        p->exit_status = 0;
        p->state = READY;
        return p;
    }
    return NULL;
}

bool process_run(struct process *p)
{
    if (current || !p || p->state != READY)
        return false;
    current = p;
    p->state = RUNNING;
    vm_activate(&p->space);
    p->exit_status = user_enter(p->context + 1);
    vm_kernel();
    p->state = EXITED;
    current = NULL;
    return true;
}

bool process_reap(struct process *p)
{
    if (!p || p->state != EXITED)
        return false;
    vm_destroy(&p->space);
    page_free(p->kernel_stack);
    p->kernel_stack = NULL;
    p->context = NULL;
    p->trap_frame = NULL;
    p->pid = 0;
    p->state = UNUSED;
    return true;
}

long user_run(void (*entry)(void))
{
    struct process *p = process_create(entry);
    if (!p) {
        uart_puts("cannot create process\n");
        return -1;
    }
    process_run(p);
    long status = p->exit_status;
    process_reap(p);
    return status;
}

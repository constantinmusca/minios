#include "process.h"
#include "pages.h"
#include "user.h"
#include "uart.h"

extern char __user_stack_top[];
extern void user_enter(void);
extern void context_switch(struct context *out, const struct context *in);

_Static_assert(sizeof(struct context) == 120, "switch.S context size");
static struct context scheduler;

_Static_assert(sizeof(struct frame) == 256, "trap.S frame size");
static struct process table[PROCESS_LIMIT];
static uint64_t next_pid = 1;
static struct process *current;
enum { SLICE_TICKS = 2 };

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
        p->trap_frame = top - 1;
        p->context.ra = (uintptr_t)user_enter;
        p->context.sp = (uintptr_t)p->trap_frame;
        p->context.status = 0; // user_enter sets SPIE and clears SPP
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

// A turn ends on a voluntary yield, a user timer preemption or exit.
bool process_run(struct process *p)
{
    if (current || !p || p->state != READY)
        return false;
    uintptr_t status;
    __asm__ volatile ("csrrci %0, sstatus, 2" : "=r"(status) :: "memory");
    current = p;
    p->ticks_left = SLICE_TICKS;
    p->state = RUNNING;
    vm_activate(&p->space);
    context_switch(&scheduler, &p->context);
    vm_kernel();
    current = NULL;
    if (status & 2)
        __asm__ volatile ("csrsi sstatus, 2" ::: "memory");
    return true;
}

// One turn per ready slot per pass, including the last surviving process.
bool schedule_round(void)
{
    bool ran = false;
    for (unsigned i = 0; i < PROCESS_LIMIT; ++i)
        if (process_run(&table[i]))
            ran = true;
    return ran;
}

void schedule(void)
{
    while (schedule_round()) {
    }
}

// Only user-mode timer traps charge a slice. The interrupted PC stays
// unchanged so sret retries the instruction that was about to execute.
void process_tick(void)
{
    if (current && --current->ticks_left == 0)
        process_yield();
}

void process_yield(void)
{
    current->state = READY;
    context_switch(&current->context, &scheduler);
}

_Noreturn void process_exit(long status)
{
    current->exit_status = status;
    current->state = EXITED;
    context_switch(&current->context, &scheduler);
    __builtin_unreachable();
}

static void release(struct process *p)
{
    vm_destroy(&p->space);
    page_free(p->kernel_stack);
    p->kernel_stack = NULL;
    p->trap_frame = NULL;
    p->pid = 0;
    p->state = UNUSED;
}

bool process_reap(struct process *p)
{
    if (!p || p->state != EXITED)
        return false;
    release(p);
    return true;
}

bool process_create_pair(void (*first)(void), void (*second)(void),
                         struct process **a, struct process **b)
{
    *a = process_create(first);
    if (!*a)
        return false;
    *b = process_create(second);
    if (!*b) {
        release(*a);
        *a = NULL;
        return false;
    }
    return true;
}

bool process_pair(void (*first)(void), void (*second)(void), long results[2])
{
    struct process *a, *b;
    if (!process_create_pair(first, second, &a, &b))
        return false;
    schedule();
    results[0] = a->exit_status;
    results[1] = b->exit_status;
    process_reap(a);
    process_reap(b);
    return true;
}

long user_run(void (*entry)(void))
{
    struct process *p = process_create(entry);
    if (!p) {
        uart_puts("cannot create process\n");
        return -1;
    }
    schedule();
    long status = p->exit_status;
    process_reap(p);
    return status;
}

#include "process.h"
#include "elf.h"
#include "irq.h"
#include "sync.h"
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

static struct process *create(uintptr_t entry, const uint8_t *image, size_t size)
{
    for (unsigned i = 0; i < PROCESS_LIMIT; ++i) {
        struct process *p = &table[i];
        if (p->state != UNUSED)
            continue;
        p->kernel_stack = page_alloc();
        if (!p->kernel_stack)
            return NULL;
        bool loaded = image ? elf_load(&p->space, image, size, &entry) : vm_create(&p->space);
        if (!loaded) {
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
        p->trap_frame->pc = entry;
        p->trap_frame->sp = (uintptr_t)__user_stack_top;
        p->wakeups = 0;
        p->pid = next_pid++;
        p->exit_status = 0;
        p->state = READY;
        return p;
    }
    return NULL;
}

struct process *process_create(void (*entry)(void))
{
    return entry ? create((uintptr_t)entry, NULL, 0) : NULL;
}

struct process *process_create_elf(const uint8_t *image, size_t size)
{
    return image ? create(0, image, size) : NULL;
}

// A turn ends on yield, preemption, blocking or exit.
bool process_run(struct process *p)
{
    if (current || !p || p->state != READY)
        return false;
    uintptr_t status = irq_save();
    current = p;
    p->ticks_left = SLICE_TICKS;
    p->state = RUNNING;
    vm_activate(&p->space);
    context_switch(&scheduler, &p->context);
    vm_kernel();
    current = NULL;
    irq_restore(status);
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
    for (;;) {
        if (schedule_round())
            continue;

        // A reader may have woken after the scan passed its slot.
        uintptr_t status = irq_save();
        bool ready = false, blocked = false;
        for (unsigned i = 0; i < PROCESS_LIMIT; ++i) {
            ready |= table[i].state == READY;
            blocked |= table[i].state == BLOCKED;
        }
        if (!ready && blocked)
            irq_wait();
        irq_restore(status);
        if (!ready && !blocked)
            return;
    }
}

struct process *process_current(void)
{
    return current;
}

void wait_sleep(struct wait_queue *q)
{
    current->wait_next = NULL;
    if (q->tail)
        q->tail->wait_next = current;
    else
        q->head = current;
    q->tail = current;
    current->state = BLOCKED;
    context_switch(&current->context, &scheduler);
}

int wait_wake_one(struct wait_queue *q)
{
    struct process *p = q->head;
    if (!p)
        return 0;
    q->head = p->wait_next;
    if (!q->head)
        q->tail = NULL;
    p->wait_next = NULL;
    ++p->wakeups;
    p->state = READY;
    return 1;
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
    fs_close_all(current);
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
    return process_wait(process_create(entry));
}

long process_wait(struct process *p)
{
    if (!p) {
        uart_puts("cannot create process\n");
        return -1;
    }
    schedule();
    long status = p->exit_status;
    process_reap(p);
    return status;
}

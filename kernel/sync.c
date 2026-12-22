#include "irq.h"
#include "process.h"
#include "sync.h"

void sem_wait(struct semaphore *s)
{
    uintptr_t status = irq_save();
    if (s->permits)
        --s->permits;
    else
        wait_sleep(&s->waiters);
    irq_restore(status);
}

void sem_post(struct semaphore *s)
{
    uintptr_t status = irq_save();
    // Hand the permit directly to the oldest sleeper to prevent barging.
    if (!wait_wake_one(&s->waiters))
        ++s->permits;
    irq_restore(status);
}

static struct semaphore lock = { .permits = 1 };
static unsigned counter;

void counter_reset(void)
{
    counter = 0;
}

unsigned counter_value(void)
{
    return counter;
}

unsigned counter_increment(int locked)
{
    if (locked)
        sem_wait(&lock);
    unsigned snapshot = counter;
    // Force the same interleaving in both runs. A semaphore holder can
    // switch out while the other process sleeps waiting for the permit.
    process_yield();
    counter = snapshot + 1;
    if (locked)
        sem_post(&lock);
    return counter;
}

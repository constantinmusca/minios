#pragma once

struct wait_queue {
    struct process *head, *tail;
};

// Call with interrupts masked, from a process for sleep.
void wait_sleep(struct wait_queue *q);
int wait_wake_one(struct wait_queue *q);

struct semaphore {
    unsigned permits;
    struct wait_queue waiters;
};

void sem_wait(struct semaphore *s);
void sem_post(struct semaphore *s);

// Teaching example used by the scheduling tests.
void counter_reset(void);
unsigned counter_value(void);
unsigned counter_increment(int locked);

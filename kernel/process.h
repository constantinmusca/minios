#pragma once

#include "vm.h"
#include "fs.h"
#include "syscall.h"

enum { PROCESS_LIMIT = 8 };
enum process_state { UNUSED, READY, RUNNING, BLOCKED, EXITED };

// Matches save_regs in trap.S. Slot zero stores the user PC.
struct frame {
    uint64_t pc;
    uint64_t ra;
    uint64_t sp;
    uint64_t rest[29];
};

// Callee-saved kernel registers and trap return state, matching switch.S.
struct context {
    uint64_t ra, sp, saved[12], status;
};

struct process {
    uint64_t pid, parent, waiting;
    bool detached;
    char name[NAME_CAP];
    enum process_state state;
    struct address_space space;
    void *kernel_stack;
    struct context context;
    struct frame *trap_frame;
    struct process *wait_next;
    unsigned wakeups;
    unsigned ticks_left;
    struct descriptor fds[FD_LIMIT];
    long exit_status;
};

struct process *process_create(void (*entry)(void));
struct process *process_create_elf(const uint8_t *image, size_t size);
long process_wait(struct process *p);
long process_launch(const char *path, bool detached);
long process_spawn(uintptr_t path, unsigned long detached, bool demo);
long process_join(uint64_t pid);
long process_kill(uint64_t pid);
long process_info(unsigned long index, uintptr_t dst);
bool process_run(struct process *p);
bool schedule_round(void);
void schedule(void);
struct process *process_current(void);
void process_tick(void);
bool process_create_pair(void (*first)(void), void (*second)(void),
                         struct process **a, struct process **b);
bool process_pair(void (*first)(void), void (*second)(void), long results[2]);
void process_yield(void);
_Noreturn void process_exit(long status);
bool process_reap(struct process *p);

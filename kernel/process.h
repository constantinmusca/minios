#pragma once

#include "vm.h"

enum { PROCESS_LIMIT = 8 };
enum process_state { UNUSED, READY, RUNNING, EXITED };

// Matches save_regs in trap.S. Slot zero stores the user PC.
struct frame {
    uint64_t pc;
    uint64_t ra;
    uint64_t sp;
    uint64_t rest[29];
};

struct process {
    uint64_t pid;
    enum process_state state;
    struct address_space space;
    void *kernel_stack;
    struct frame *context;
    struct frame *trap_frame;
    long exit_status;
};

struct process *process_create(void (*entry)(void));
bool process_run(struct process *p);
bool process_reap(struct process *p);

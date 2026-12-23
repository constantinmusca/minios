#pragma once

enum { O_CREATE = 1 };

// MiniOS U-mode ABI. These numbers are independent of OpenSBI.
enum {
    SYS_PUTCHAR = 1,
    SYS_TICKS = 2,
    SYS_EXIT = 3,
    SYS_YIELD = 4,
    SYS_GETCHAR = 5,
    SYS_DEMO_INCREMENT = 6,
    SYS_OPEN = 7,
    SYS_READ = 8,
    SYS_WRITE = 9,
    SYS_CLOSE = 10,
    SYS_SPAWN, SYS_WAIT, SYS_KILL, SYS_PS, SYS_LIST,
    SYS_MEM, SYS_ALLOC, SYS_FREE, SYS_DEMO,
};

enum { SPAWN_FAILED = -2 };
enum { NAME_CAP = 32, PATH_CAP = 64 };
struct process_info {
    unsigned long pid;
    char state[8];
    char name[NAME_CAP];
};

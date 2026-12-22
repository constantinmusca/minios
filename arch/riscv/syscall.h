#pragma once

// MiniOS U-mode ABI. These numbers are independent of OpenSBI.
enum {
    SYS_PUTCHAR = 1,
    SYS_TICKS = 2,
    SYS_EXIT = 3,
    SYS_YIELD = 4,
    SYS_GETCHAR = 5,
    SYS_DEMO_INCREMENT = 6,
};

#pragma once

// Called by the supervisor shell with interrupts enabled.
// Returns an 8-bit exit status or -1 for a fault or breakpoint.
long user_run(void (*entry)(void));
void user_hello(void);
void user_demo(void);
void user_fault(void);

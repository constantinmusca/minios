#pragma once

// Called by the supervisor shell with interrupts enabled.
void user_run(void (*entry)(void));
void user_demo(void);
void user_fault(void);

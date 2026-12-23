#pragma once

// Called by the supervisor shell with interrupts enabled.
// Returns an 8-bit exit status or -1 for a fault or breakpoint.
long user_run(void (*entry)(void));
void user_save(void);
void user_cat(void);
void user_fscheck(void);
void user_reader(void);
void user_increment(void);
void user_count(void);
void user_a(void);
void user_b(void);
void user_store(void);
void user_data(void);
void user_write_code(void);
void user_read_kernel(void);
void user_unmapped(void);
void user_hello(void);
void user_demo(void);
void user_fault(void);

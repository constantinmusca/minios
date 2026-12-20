#pragma once

#include <stdint.h>

void timer_start(void);
void timer_interrupt(void);
uint64_t timer_ticks(void);

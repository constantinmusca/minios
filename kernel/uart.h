#pragma once

#include <stdint.h>

void uart_puts(const char *text);
void uart_hex(uint64_t value);

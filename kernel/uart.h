#pragma once

#include <stdint.h>

char uart_getc(void);
void uart_putc(char c);
void uart_decimal(uint64_t value);
void uart_puts(const char *text);
void uart_hex(uint64_t value);

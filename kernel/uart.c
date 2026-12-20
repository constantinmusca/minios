#include "uart.h"

// QEMU virt's 16550 UART uses byte-wide registers.
#define UART ((volatile uint8_t *)0x10000000UL)
#define LINE_STATUS 5
#define TX_EMPTY (1u << 5)

static void uart_putc(char c)
{
    while (!(UART[LINE_STATUS] & TX_EMPTY)) {
        // Wait for space in the transmit register.
    }
    UART[0] = c;
}

void uart_puts(const char *text)
{
    while (*text) {
        if (*text == '\n')
            uart_putc('\r');
        uart_putc(*text++);
    }
}

void uart_hex(uint64_t value)
{
    uart_puts("0x");
    for (int shift = 60; shift >= 0; shift -= 4)
        uart_putc("0123456789abcdef"[(value >> shift) & 0xf]);
}

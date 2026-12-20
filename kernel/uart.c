#include "uart.h"

// QEMU virt's 16550 UART uses byte-wide registers.
#define UART ((volatile uint8_t *)0x10000000UL)
#define LINE_STATUS 5
#define RX_READY (1u << 0)
#define TX_EMPTY (1u << 5)

void uart_putc(char c)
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

char uart_getc(void)
{
    while (!(UART[LINE_STATUS] & RX_READY)) {
        // Poll with supervisor interrupts enabled.
    }
    return UART[0];
}

void uart_decimal(uint64_t value)
{
    char digits[20];
    unsigned count = 0;
    do {
        digits[count++] = '0' + value % 10;
        value /= 10;
    } while (value);
    while (count)
        uart_putc(digits[--count]);
}

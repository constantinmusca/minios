#include "irq.h"
#include "plic.h"
#include "process.h"
#include "sync.h"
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

#define IER 1
#define CLAIM (*(volatile uint32_t *)(PLIC_CONTEXT + 4))
static uint8_t input[256];
static unsigned head, count;
static struct wait_queue readers;

void uart_init(void)
{
    ((volatile uint32_t *)PLIC_PRIORITY)[UART_IRQ] = 1;
    *(volatile uint32_t *)(PLIC_ENABLE + 0x80) = 1u << UART_IRQ;
    *(volatile uint32_t *)PLIC_CONTEXT = 0;
    UART[IER] = 1; // Received data available
    __asm__ volatile ("csrs sie, %0" :: "r"(1UL << 9) : "memory");
}

void uart_interrupt(void)
{
    uint32_t source = CLAIM;
    if (source == UART_IRQ) {
        while (count < sizeof input && (UART[LINE_STATUS] & RX_READY)) {
            input[(head + count) % sizeof input] = UART[0];
            ++count;
            wait_wake_one(&readers);
        }
        if (count == sizeof input)
            UART[IER] = 0; // Resume RX interrupts once a slot opens.
    }
    if (source)
        CLAIM = source;
}

char uart_getc(void)
{
    uintptr_t status = irq_save();
    while (!count) {
        if (process_current()) {
            // The empty check and queue insertion share one critical section.
            wait_sleep(&readers);
        } else {
            irq_wait();
            irq_restore(status);
            status = irq_save();
        }
    }
    char c = input[head];
    head = (head + 1) % sizeof input;
    if (count-- == sizeof input)
        UART[IER] = 1;
    irq_restore(status);
    return c;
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

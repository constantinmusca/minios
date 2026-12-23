#include "lib.h"

int main(void)
{
    // Check the syscall boundary from an independent address space.
    long before = mem();
    long address = alloc_page();
    if (address < 0 || (address & 4095) || mem() != before - 1 || alloc_page() != -1)
        return 1;
    volatile uint8_t *page = (volatile uint8_t *)address;
    if (page[0] || page[4095])
        return 2;
    page[4095] = 42;
    if (free_page() != address || mem() != before || free_page() != -1)
        return 3;
    if (list("/bin", 0, (char *)address) != -1 || ps(0, (void *)address) != -1 ||
        spawn((const char *)address, 0) != -1 || wait(1) != -1 || kill(1) != -1)
        return 4;
    // Leave a fresh page for automatic cleanup on exit.
    if (alloc_page() != address || page[4095] != 0)
        return 5;
    putchar('B');
    putchar('\n');
    return 42;
}

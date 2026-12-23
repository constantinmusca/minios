#include "lib.h"

static void print_number(uint64_t n)
{
    if (n >= 10)
        print_number(n / 10);
    putchar('0' + n % 10);
}

// Exercise initialized data and zero fill beyond the first data page.
static volatile int status = 7;
static volatile unsigned char scratch[4097];

int main(void)
{
    if (status != 7 || scratch[0] || scratch[4096])
        return 2;
    scratch[0] = scratch[4096] = 1;
    // Exercise the error path before issuing a valid call.
    if (user_call(999, 42) != -1)
        exit(1);

    const char *message = "Hello from user space!\nticks = ";
    while (*message)
        putchar(*message++);
    print_number(ticks());
    putchar('\n');
    return status;
}

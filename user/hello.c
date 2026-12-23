#include "lib.h"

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

    print("Hello from user space!\n");
    return 0;
}

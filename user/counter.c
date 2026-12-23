#include "lib.h"

static volatile uint64_t count;

int main(void)
{
    for (;;) {
        for (unsigned i = 0; i < 100000; ++i)
            ++count;
        yield();
    }
}

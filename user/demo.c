#include "user.h"
#include "lib.h"

void user_demo(void)
{
    // Keep the snapshot on the user stack across at least one timer trap.
    volatile uint64_t start = ticks();
    while (ticks() == start) {
    }
    __asm__ volatile ("ebreak");
}

static void print_number(uint64_t n)
{
    if (n >= 10)
        print_number(n / 10);
    putchar('0' + n % 10);
}

void user_hello(void)
{
    // Exercise the error path before issuing a valid call.
    if (user_call(999, 42) != -1)
        exit(1);

    const char *message = "Hello from user space!\nticks = ";
    while (*message)
        putchar(*message++);
    print_number(ticks());
    putchar('\n');
    exit(7);
}

void user_fault(void)
{
    __asm__ volatile ("csrr zero, sstatus");
    // Reaching this breakpoint would mean the privilege check failed.
    __asm__ volatile ("ebreak");
}

// These symbols name virtual addresses selected by the linker.
extern volatile uint64_t __user_data[], __user_guard[];
extern volatile unsigned char __user_text[], __kernel_text[];

void user_data(void)
{
    if (__user_data[0] != 0)
        exit(1);
    __user_data[0] = 1234;
    exit(__user_data[0] == 1234 ? 0 : 2);
}

void user_write_code(void)
{
    __user_text[0] = 0;
    exit(1);
}

void user_read_kernel(void)
{
    (void)__kernel_text[0];
    exit(1);
}

void user_unmapped(void)
{
    (void)__user_guard[0];
    exit(1);
}

// The process test seeds word 1 through each page's supervisor mapping.
// All instances write the same virtual address from User mode.
void user_store(void)
{
    __user_data[0] = __user_data[1] + 100;
    exit(0);
}

// Different starting values make a swapped or shared stack observable.
static void alternate(char letter, unsigned start)
{
    volatile unsigned counter = start;
    for (unsigned i = 0; i < 3; ++i) {
        putchar(letter);
        ++counter;
        yield();
        if (counter != start + i + 1)
            exit(1);
    }
    if (letter == 'B')
        yield(); // A has exited. B must still be scheduled again.
    exit(counter);
}

void user_a(void)
{
    alternate('A', 10);
}

void user_b(void)
{
    alternate('B', 20);
}

// No system calls inside the loop. Only the scheduler can give the other
// instance a turn and set this process's private stop flag.
void user_count(void)
{
    while (!__user_data[1])
        ++__user_data[0];
    exit(0);
}

void user_reader(void)
{
    exit(getchar());
}

void user_increment(void)
{
    exit(user_call(SYS_DEMO_INCREMENT, __user_data[0]));
}

void user_save(void)
{
    int fd = open("/home/note", O_CREATE);
    static const char message[] = "Hello from RAM!";
    if (fd < 0 || write(fd, message, sizeof message - 1) != sizeof message - 1)
        exit(1);
    // Intentionally leave this descriptor for process_exit to reclaim.
    exit(0);
}

void user_cat(void)
{
    int fd = open("/home/note", 0);
    if (fd < 0)
        exit(1);
    char c;
    long n;
    while ((n = read(fd, &c, 1)) == 1)
        putchar(c);
    putchar('\n');
    exit(n == 0 && close(fd) == 0 ? 0 : 2);
}

void user_fscheck(void)
{
    if (open("/tmp/missing", 0) != -1 || open("/no/child", O_CREATE) != -1 ||
        open("/tmp", O_CREATE) != -1)
        exit(1);
    int first = open("/tmp/check", O_CREATE);
    if (first != 0 || write(first, "abcd", 4) != 4 || close(first) != 0)
        exit(2);
    char buf[4];
    if (read(first, buf, 1) != -1 || write(first, buf, 1) != -1 || close(first) != -1)
        exit(3);
    int a = open("/tmp/check", 0);
    int b = open("/tmp/check", 0);
    if (a != 0 || b != 1 || read(a, buf, 2) != 2 || buf[1] != 'b' ||
        read(b, buf, 1) != 1 || buf[0] != 'a')
        exit(4);
    // A failed copy must leave both the prefix and descriptor position intact.
    char *edge = (char *)((uintptr_t)__user_guard - 1);
    *edge = '!';
    if (read(a, edge, 2) != -1 || *edge != '!' || write(b, edge, 2) != -1 ||
        open(edge, O_CREATE) != -1 || read(a, (void *)__user_text, 1) != -1 ||
        write(b, (const void *)__kernel_text, 1) != -1)
        exit(5);
    if (read(a, buf, 4) != 2 || buf[0] != 'c' || buf[1] != 'd' ||
        read(a, buf, 1) != 0 || read(b, buf, 1) != 1 || buf[0] != 'b')
        exit(6);
    // The final byte of user rodata and first byte of user data are readable.
    const char *boundary = (const char *)((uintptr_t)__user_data - 1);
    if (write(b, boundary, 2) != 2)
        exit(7);
    for (int i = 2; i < 8; ++i)
        if (open("/tmp/check", 0) != i)
            exit(8);
    if (open("/tmp/check", 0) != -1)
        exit(9);
    exit(0);
}

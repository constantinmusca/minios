#include "vm.h"
#include "pages.h"
#include "uart.h"
#include "user.h"

extern char _start[], __kernel_text[], __kernel_rodata[], __kernel_data[], __pages_end[];
extern char __user_text[], __user_rodata[], __user_data[], __user_stack[];
extern long user_enter(void (*entry)(void));

enum { V = 1, R = 2, W = 4, X = 8, U = 16, A = 64, D = 128 };
typedef uint64_t pte;
static pte *root;

static void *zero_page(void)
{
    volatile uint64_t *page = page_alloc();
    if (page)
        for (size_t i = 0; i < PAGE_SIZE / sizeof(*page); ++i)
            page[i] = 0;
    return (void *)page;
}

// All intermediate tables live in the supervisor identity mapping.
// Each of the three VPN fields selects one of 512 entries.
static pte *walk(uintptr_t va, bool create)
{
    pte *table = root;
    for (int level = 2; level > 0; --level) {
        pte *slot = &table[(va >> (12 + 9 * level)) & 511];
        if (!(*slot & V)) {
            if (!create)
                return NULL;
            void *child = zero_page();
            if (!child)
                return NULL;
            *slot = ((uintptr_t)child >> 12 << 10) | V;
        }
        if (*slot & (R | W | X))
            return NULL;
        table = (pte *)(*slot >> 10 << 12);
    }
    return &table[(va >> 12) & 511];
}

static void flush(void)
{
    __asm__ volatile ("sfence.vma zero, zero" ::: "memory");
}

static _Noreturn void fail(void)
{
    uart_puts("Fatal: invalid Sv39 mapping\n");
    for (;;)
        __asm__ volatile ("wfi");
}

static void map(uintptr_t va, uintptr_t pa, unsigned flags)
{
    pte *slot = walk(va, true);
    if (!slot || (*slot & V) || ((va | pa) & (PAGE_SIZE - 1)))
        fail();
    *slot = (pa >> 12 << 10) | flags | V | A | ((flags & W) ? D : 0);
}

static void identity(char *start, char *end, unsigned flags)
{
    for (uintptr_t va = (uintptr_t)start; va < (uintptr_t)end; va += PAGE_SIZE)
        map(va, va, flags);
}

void vm_init(void)
{
    root = zero_page();
    if (!root)
        fail();
    identity(_start, __user_text, R | X);
    identity(__kernel_text, __kernel_rodata, R | X);
    identity(__kernel_rodata, __kernel_data, R);
    identity(__kernel_data, __pages_end, R | W);
    map(0x10000000, 0x10000000, R | W); // UART

    // Mode 8 selects Sv39. ASID zero is sufficient for our single root.
    uintptr_t satp = (8UL << 60) | ((uintptr_t)root >> 12);
    flush();
    __asm__ volatile ("csrw satp, %0" :: "r"(satp) : "memory");
    flush();
}

static void unmap(char *start, char *end)
{
    for (uintptr_t va = (uintptr_t)start; va < (uintptr_t)end; va += PAGE_SIZE) {
        pte *slot = walk(va, false);
        if (!slot || !(*slot & U))
            fail();
        *slot = 0;
    }
}

long user_run(void (*entry)(void))
{
    void *data = zero_page();
    void *stack = zero_page();
    if (!data || !stack) {
        if (data)
            page_free(data);
        if (stack)
            page_free(stack);
        uart_puts("insufficient memory\n");
        return -1;
    }

    identity(__user_text, __user_rodata, U | R | X);
    identity(__user_rodata, __user_data, U | R);
    map((uintptr_t)__user_data, (uintptr_t)data, U | R | W);
    map((uintptr_t)__user_stack, (uintptr_t)stack, U | R | W);
    flush();
    long result = user_enter(entry);

    // All exits and faults return here. Invalidate before recycling frames.
    unmap(__user_text, __user_data + PAGE_SIZE);
    unmap(__user_stack, __user_stack + PAGE_SIZE);
    flush();
    if (!page_free(stack) || !page_free(data))
        fail();
    return result;
}

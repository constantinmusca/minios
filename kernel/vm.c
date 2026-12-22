#include "vm.h"
#include "plic.h"
#include "pages.h"
#include "uart.h"


extern char _start[], __kernel_text[], __kernel_rodata[], __kernel_data[], __pages_end[];
extern char __user_text[], __user_rodata[], __user_data[], __user_stack[];


enum { V = 1, R = 2, W = 4, X = 8, U = 16, A = 64, D = 128 };
typedef uint64_t pte;
static struct address_space kernel;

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
static pte *walk(pte *table, uintptr_t va)
{
    for (int level = 2; level > 0; --level) {
        pte *slot = &table[(va >> (12 + 9 * level)) & 511];
        if (!(*slot & V)) {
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

static bool map(pte *root, uintptr_t va, uintptr_t pa, unsigned flags)
{
    pte *slot = walk(root, va);
    if (!slot)
        return false;
    if ((*slot & V) || ((va | pa) & (PAGE_SIZE - 1)))
        fail();
    *slot = (pa >> 12 << 10) | flags | V | A | ((flags & W) ? D : 0);
    return true;
}

static bool identity(pte *root, char *start, char *end, unsigned flags)
{
    for (uintptr_t va = (uintptr_t)start; va < (uintptr_t)end; va += PAGE_SIZE)
        if (!map(root, va, va, flags))
            return false;
    return true;
}

// Rebuild the supervisor mappings in every tree. Only the mapped physical
// kernel image and devices are shared, never the intermediate tables.
static bool kernel_mappings(pte *root)
{
    return root && identity(root, _start, __user_text, R | X)
        && identity(root, __kernel_text, __kernel_rodata, R | X)
        && identity(root, __kernel_rodata, __kernel_data, R)
        && identity(root, __kernel_data, __pages_end, R | W)
        && map(root, PLIC_PRIORITY, PLIC_PRIORITY, R | W)
        && map(root, PLIC_ENABLE, PLIC_ENABLE, R | W)
        && map(root, PLIC_CONTEXT, PLIC_CONTEXT, R | W)
        && map(root, 0x10000000, 0x10000000, R | W);
}

void vm_activate(const struct address_space *space)
{
    // All roots reuse ASID zero. Drop stale translations on every switch.
    uintptr_t satp = (8UL << 60) | ((uintptr_t)space->root >> 12);
    flush();
    __asm__ volatile ("csrw satp, %0" :: "r"(satp) : "memory");
    flush();
}

void vm_kernel(void)
{
    vm_activate(&kernel);
}

void vm_init(void)
{
    kernel.root = zero_page();
    if (!kernel_mappings(kernel.root))
        fail();
    vm_kernel();
}

// Only non-leaf entries own child tables. Leaf mappings include the
// kernel's entire physical page pool, which must never be freed here.
static void free_tables(pte *table)
{
    for (size_t i = 0; i < PAGE_SIZE / sizeof(pte); ++i) {
        pte entry = table[i];
        if ((entry & (V | R | W | X)) == V)
            free_tables((pte *)(entry >> 10 << 12));
    }
    if (!page_free(table))
        fail();
}

// The caller must switch away from this address space first.
void vm_destroy(struct address_space *space)
{
    if (space->root)
        free_tables(space->root);
    if (space->stack && !page_free(space->stack))
        fail();
    if (space->data && !page_free(space->data))
        fail();
    space->root = NULL;
    space->stack = NULL;
    space->data = NULL;
}

bool vm_create(struct address_space *space)
{
    space->data = zero_page();
    space->stack = zero_page();
    pte *root = space->root = zero_page();
    if (!space->data || !space->stack || !kernel_mappings(root)
        || !identity(root, __user_text, __user_rodata, U | R | X)
        || !identity(root, __user_rodata, __user_data, U | R)
        || !map(root, (uintptr_t)__user_data, (uintptr_t)space->data, U | R | W)
        || !map(root, (uintptr_t)__user_stack, (uintptr_t)space->stack, U | R | W)) {
        vm_destroy(space);
        return false;
    }
    return true;
}

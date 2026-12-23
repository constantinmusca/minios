#include "vm.h"
#include "plic.h"
#include "pages.h"
#include "uart.h"


extern char _start[], __kernel_text[], __kernel_rodata[], __kernel_data[], __pages_end[];
extern char __user_text[], __user_rodata[], __user_data[], __user_stack[];


enum { V = 1, R = 2, W = 4, X = 8, U = 16, A = 64, D = 128, OWNED = 256 };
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
static pte *walk(pte *table, uintptr_t va, bool create)
{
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

static bool map(pte *root, uintptr_t va, uintptr_t pa, unsigned flags)
{
    pte *slot = walk(root, va, true);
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
        // RSW bit 8 marks private ELF pages, including partially loaded images.
        if ((entry & OWNED) && !page_free((void *)(entry >> 10 << 12)))
            fail();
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

bool vm_create_image(struct address_space *space)
{
    space->data = NULL;
    space->stack = zero_page();
    pte *root = space->root = zero_page();
    if (!space->stack || !kernel_mappings(root)
        || !map(root, (uintptr_t)__user_stack, (uintptr_t)space->stack, U | R | W)) {
        vm_destroy(space);
        return false;
    }
    return true;
}

bool vm_image_page(struct address_space *space, uintptr_t va, bool writable,
                   bool executable, size_t offset, const uint8_t *src, size_t count)
{
    uint8_t *page = zero_page();
    if (!page)
        return false;
    for (size_t i = 0; i < count; ++i)
        page[offset + i] = src[i];
    unsigned flags = OWNED | U | R | (writable ? W : 0) | (executable ? X : 0);
    if (!map(space->root, va, (uintptr_t)page, flags)) {
        page_free(page);
        return false;
    }
    return true;
}

bool vm_create(struct address_space *space)
{
    if (!vm_create_image(space))
        return false;
    pte *root = space->root;
    space->data = zero_page();
    if (!space->data
        || !identity(root, __user_text, __user_rodata, U | R | X)
        || !identity(root, __user_rodata, __user_data, U | R)
        || !map(root, (uintptr_t)__user_data, (uintptr_t)space->data, U | R | W)) {
        vm_destroy(space);
        return false;
    }
    return true;
}

// Syscalls run with interrupts masked and the caller's root active. Only
// lower-half Sv39 addresses are used for MiniOS user mappings.
bool vm_copy(const struct address_space *space, uintptr_t user, uint8_t *kernel_buf,
             unsigned count, bool to_user)
{
    if (!count)
        return true;
    const uintptr_t limit = 1UL << 38;
    if (user >= limit || count > limit - user)
        return false;
    unsigned required = V | U | (to_user ? W : R);
    for (uintptr_t page = user & ~(PAGE_SIZE - 1UL); page < user + count; page += PAGE_SIZE) {
        pte *slot = walk(space->root, page, false);
        if (!slot || (*slot & required) != required)
            return false;
    }

    // Enable supervisor access to U pages only for the validated byte copy.
    const uintptr_t sum = 1UL << 18;
    volatile uint8_t *bytes = (volatile uint8_t *)user;
    __asm__ volatile ("csrs sstatus, %0" :: "r"(sum) : "memory");
    for (unsigned i = 0; i < count; ++i) {
        if (to_user)
            bytes[i] = kernel_buf[i];
        else
            kernel_buf[i] = bytes[i];
    }
    __asm__ volatile ("csrc sstatus, %0" :: "r"(sum) : "memory");
    return true;
}

bool vm_copy_path(const struct address_space *space, char *dst, uintptr_t src, unsigned limit)
{
    for (unsigned i = 0; i < limit; ++i) {
        if (!vm_copy(space, src + i, (uint8_t *)&dst[i], 1, false))
            return false;
        if (!dst[i])
            return true;
    }
    return false;
}

// ELF processes have a spare slot in the stack's existing leaf table.
// The guard immediately above it remains unmapped.
long vm_alloc_user(struct address_space *space)
{
    uintptr_t va = (uintptr_t)__user_data;
    pte *slot = walk(space->root, va, false);
    if (!slot || (*slot & V) || !vm_image_page(space, va, true, false, 0, NULL, 0))
        return -1;
    flush();
    return va;
}

long vm_free_user(struct address_space *space)
{
    uintptr_t va = (uintptr_t)__user_data;
    pte *slot = walk(space->root, va, false);
    if (!slot || !(*slot & OWNED))
        return -1;
    void *page = (void *)(*slot >> 10 << 12);
    *slot = 0;
    flush();
    if (!page_free(page))
        fail();
    return va;
}

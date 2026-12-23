#include "elf.h"
#include "pages.h"
#include "plic.h"

_Static_assert(sizeof(struct elf_header) == 64, "ELF64 header");
_Static_assert(sizeof(struct elf_segment) == 56, "ELF64 program header");

enum { LOAD = 1, DYNAMIC = 2, INTERP = 3, TLS = 7, EXEC = 1, WRITE = 2, READ = 4 };
// Keep the null page unmapped and stay below the PLIC, UART and kernel.
enum { IMAGE_END = PLIC_PRIORITY };

static bool valid_header(const struct elf_header *h, size_t size)
{
    const uint8_t *id = h->ident;
    return id[0] == 0x7f && id[1] == 'E' && id[2] == 'L' && id[3] == 'F'
        && id[4] == 2 && id[5] == 1 && id[6] == 1
        && h->type == 2 && h->machine == 243 && h->version == 1
        && !(h->flags & ~1U) // soft-float LP64, optional compressed instructions
        && !(h->entry & 1) && h->ehsize == sizeof(*h)
        && h->phentsize == sizeof(struct elf_segment) && h->phnum
        && h->phoff >= sizeof(*h) && !(h->phoff & 7) && h->phoff <= size
        && h->phnum <= (size - h->phoff) / sizeof(struct elf_segment);
}

static bool valid_segments(const struct elf_segment *segments, unsigned count,
                           size_t size, uintptr_t entry)
{
    uintptr_t next = PAGE_SIZE;
    bool executable_entry = false;
    for (unsigned i = 0; i < count; ++i) {
        const struct elf_segment *s = &segments[i];
        if (s->type == INTERP || s->type == DYNAMIC || s->type == TLS)
            return false;
        if (s->type != LOAD)
            continue;
        if (s->offset > size || s->filesz > size - s->offset || s->filesz > s->memsz
            || s->va < next || s->va >= IMAGE_END || s->memsz > IMAGE_END - s->va)
            return false;
        if (s->align > 1 && ((s->align & (s->align - 1))
            || ((s->va ^ s->offset) & (s->align - 1))))
            return false;
        if (s->flags != READ && s->flags != (READ | WRITE) && s->flags != (READ | EXEC))
            return false;
        if (!s->memsz)
            continue;
        // PT_LOAD entries must be ascending and may not share a page.
        next = (s->va + s->memsz + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1UL);
        if ((s->flags & EXEC) && entry >= s->va && entry - s->va < s->filesz)
            executable_entry = true;
    }
    return executable_entry;
}

bool elf_load(struct address_space *space, const uint8_t *image, size_t size,
              uintptr_t *entry)
{
    if (!image || ((uintptr_t)image & 7) || size < sizeof(struct elf_header))
        return false;
    const struct elf_header *h = (const struct elf_header *)image;
    if (!valid_header(h, size))
        return false;
    const struct elf_segment *segments = (const struct elf_segment *)(image + h->phoff);
    if (!valid_segments(segments, h->phnum, size, h->entry) || !vm_create_image(space))
        return false;

    for (unsigned i = 0; i < h->phnum; ++i) {
        const struct elf_segment *s = &segments[i];
        if (s->type != LOAD)
            continue;
        size_t copied = 0;
        for (uintptr_t va = s->va; va < s->va + s->memsz;) {
            size_t offset = va % PAGE_SIZE;
            size_t n = s->filesz - copied;
            if (n > PAGE_SIZE - offset)
                n = PAGE_SIZE - offset;
            // Each new page starts zeroed, including the tail and all BSS pages.
            if (!vm_image_page(space, va - offset, s->flags & WRITE, s->flags & EXEC,
                               offset, image + s->offset + copied, n)) {
                vm_destroy(space);
                return false;
            }
            copied += n;
            va += PAGE_SIZE - offset;
        }
    }
    __asm__ volatile ("fence.i" ::: "memory");
    *entry = h->entry;
    return true;
}

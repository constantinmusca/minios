#pragma once

#include "vm.h"

// ELF64 on little-endian RV64. Only the program header table is loaded.
struct elf_header {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct elf_segment {
    uint32_t type, flags;
    uint64_t offset, va, pa, filesz, memsz, align;
};

bool elf_load(struct address_space *space, const uint8_t *image, size_t size,
              uintptr_t *entry);

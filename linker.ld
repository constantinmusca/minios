OUTPUT_ARCH(riscv)
ENTRY(_start)

SECTIONS
{
    /* Leave the first 2 MiB of virt RAM for OpenSBI. */
    . = 0x80200000;
    .text : {
        KEEP(*(.text.boot))
        *(.text .text.*)
    }
    .rodata : { *(.rodata .rodata.* .srodata .srodata.*) }
    .data : { *(.data .data.* .sdata .sdata.*) }
    .bss (NOLOAD) : ALIGN(8) {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.*)
        *(COMMON)
        . = ALIGN(8);
        __bss_end = .;
    }
    .stack (NOLOAD) : ALIGN(16) {
        . += 16K;
        __stack_top = .;
    }
    .user_stack (NOLOAD) : ALIGN(4096) {
        . += 4K;
        __user_stack_top = .;
    }
    .pages (NOLOAD) : ALIGN(4096) {
        __pages_start = .;
        . += 1M;
        __pages_end = .;
    }
    ASSERT(__pages_end <= 0x88000000, "Page pool exceeds 128 MiB RAM")
}

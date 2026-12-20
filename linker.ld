OUTPUT_ARCH(riscv)
ENTRY(_start)

SECTIONS
{
    /* Leave the first 2 MiB of virt RAM for OpenSBI. */
    . = 0x80200000;
    .boot : { KEEP(*(.text.boot)) }
    /* Claim user sections before the kernel wildcards. */
    .user_text : ALIGN(4096) {
        __user_text = .;
        *demo.o(.text .text.*)
        *lib.o(.text .text.*)
    }
    .user_rodata : ALIGN(4096) {
        __user_rodata = .;
        *demo.o(.rodata .rodata.* .srodata .srodata.*)
        *lib.o(.rodata .rodata.* .srodata .srodata.*)
    }
    /* Virtual addresses backed by fresh pages during each run. */
    .user_data (NOLOAD) : ALIGN(4096) {
        __user_data = .;
        . += 4096;
        __user_guard = .;
        . += 4096;
        __user_stack = .;
        . += 4096;
        __user_stack_top = .;
    }
    .text : ALIGN(4096) {
        __kernel_text = .;
        *(.text .text.*)
    }
    .rodata : ALIGN(4096) {
        __kernel_rodata = .;
        *(.rodata .rodata.* .srodata .srodata.*)
    }
    .data : ALIGN(4096) {
        __kernel_data = .;
        *(.data .data.* .sdata .sdata.*)
    }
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
    .pages (NOLOAD) : ALIGN(4096) {
        __pages_start = .;
        . += 1M;
        __pages_end = .;
    }
    ASSERT(__pages_end <= 0x88000000, "Page pool exceeds 128 MiB RAM")
}

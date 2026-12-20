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
}

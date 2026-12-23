OUTPUT_ARCH(riscv)
ENTRY(_start)

PHDRS {
    code PT_LOAD FLAGS(5);
    constants PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
}

SECTIONS {
    . = 0x400000;
    .text : { KEEP(*(.text.start)) *(.text .text.*) } :code
    .rodata : ALIGN(4096) { *(.rodata .rodata.* .srodata .srodata.*) } :constants
    .data : ALIGN(4096) { *(.data .data.* .sdata .sdata.*) } :data
    .bss (NOLOAD) : ALIGN(4096) { *(.bss .bss.* .sbss .sbss.* COMMON) } :data
}

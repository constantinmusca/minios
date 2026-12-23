    .section .rodata.ramfs,"a"
    .balign 8
    .global ramfs
ramfs:
    # Each record has a 32-byte basename, a 64-bit length and aligned data.
    .macro program name, path
1:  .asciz "\name"
    .zero 32 - (. - 1b)
    .quad 3f - 2f
2:  .incbin "\path"
3:  .balign 8
    .endm

    program hello, HELLO_PATH
    program counter, build/counter.elf
    program shell, build/shell.elf
    .global ramfs_end
ramfs_end:

# MiniOS

MiniOS is a freestanding RV64 kernel covering the first two milestones of
[the learning plan](PLAN.md).

## Boot

Put Make, Clang with RISC-V support, ld.lld, and qemu-system-riscv64 with
OpenSBI on your PATH. On macOS, use upstream LLVM Clang for this build.

Run `make run`. After the OpenSBI banner, look for a single `K` on its own
line. The kernel then waits indefinitely. Press **Ctrl+A**, release, then
press **X** (lowercase) to exit QEMU.

## Trace the handoff

Run `make inspect` with llvm-readelf and llvm-objdump on your PATH.
Check that the ELF entry matches `_start` at 0x80200000. Follow the stack
setup and the loop that clears .bss. This first kernel has no uninitialized
globals, so the loop immediately branches to the trap setup. The CPU uses
`stvec` to find `trap_entry` if a supervisor trap occurs. Boot then calls
`kmain`, which prints K through `uart_puts` and waits.

## Investigate a breakpoint

Run `make breakpoint` to boot a separate kernel that executes `ebreak`
after printing K. The trap entry saves all writable integer registers on
the kernel stack before calling the C handler. All traps currently halt
the kernel after printing three hexadecimal values.

| Register | Meaning |
| --- | --- |
| `scause` | Reason for the trap. A breakpoint has code 3. |
| `sepc` | Address of the instruction that triggered the exception. |
| `stval` | Extra information supplied by the CPU. For a breakpoint this can be zero or the instruction address. |

Exit QEMU and run `llvm-objdump -d build/breakpoint.elf | grep ebreak`.
The instruction address should match `sepc`.

Run `make test` with Python 3 and llvm-objdump to check both boots
automatically. Each VM runs for two seconds. Serial logs are saved in
`build/kernel.log` and `build/breakpoint.log`.

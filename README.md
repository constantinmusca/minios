# MiniOS

MiniOS is a freestanding RV64 kernel covering the first three milestones of
[the learning plan](PLAN.md).

## Boot

Put Make, Clang with RISC-V support, ld.lld, and qemu-system-riscv64 with
OpenSBI on your PATH. On macOS, use upstream LLVM Clang for this build.

Run `make run`. After the OpenSBI banner, look for a single `K` on its own
line. Increasing hexadecimal tick counts follow. Press **Ctrl+A**, release, then
press **X** (lowercase) to exit QEMU.

## Trace the handoff

Run `make inspect` with llvm-readelf and llvm-objdump on your PATH.
Check that the ELF entry matches `_start` at 0x80200000. Follow the stack
setup and the loop that clears .bss. This initializes the timer
counter to zero. The CPU uses
`stvec` to find `trap_entry` if a supervisor trap occurs. Boot then calls
`kmain`, which prints K through `uart_puts` and starts the timer.

## Follow a timer interrupt

The QEMU virt board has a 10 MHz time counter. In `arch/riscv/timer.c`,
`timer_start` reads it with `rdtime` and asks OpenSBI to deliver an
interrupt 1,000,000 counter units later (about 100 ms). It then enables
supervisor timer interrupts and the global supervisor interrupt flag.

On each timer interrupt, `trap_entry` saves the integer registers.
The C handler recognizes interrupt code 5, increments the tick count
and schedules the next deadline. Assembly restores the registers and
uses `sret` to resume execution. The main loop prints the latest count
when it changes and waits with `wfi` between updates.

Ticks count delivered interrupts. Delayed handling shifts the next
deadline, and a busy main loop can skip printing intermediate counts.

## Investigate a breakpoint

Run `make breakpoint` to boot a separate kernel that executes `ebreak`
after printing K. The trap entry saves all writable integer registers on
the kernel stack before calling the C handler. Unexpected traps halt
the kernel after printing three hexadecimal values.

| Register | Meaning |
| --- | --- |
| `scause` | Reason for the trap. A breakpoint has code 3. |
| `sepc` | Address of the instruction that triggered the exception. |
| `stval` | Extra information supplied by the CPU. For a breakpoint this can be zero or the instruction address. |

Exit QEMU and run `llvm-objdump -d build/breakpoint.elf | grep ebreak`.
The instruction address should match `sepc`.

Run `make test` with Python 3 and llvm-objdump to check for increasing
ticks and compare the breakpoint address with the disassembly. Each VM runs for two seconds. Serial logs are saved in
`build/kernel.log` and `build/breakpoint.log`.

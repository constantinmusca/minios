# MiniOS learning plan

Build a small, single-core operating system that boots in QEMU and gives you a serial prompt. By the end, you can type a command, watch a timer advance, and allocate and release physical memory. You should be able to trace every step from the first instruction to the response on screen.

## What the finished system looks like

A sample session might look like this. The tick count and memory addresses will vary.

```text
MiniOS ready
mini> help
help  ticks  mem  alloc  free
mini> ticks
247
mini> mem
256 pages free
mini> alloc
allocated 0x80400000
mini> mem
255 pages free
mini> free
released 0x80400000
mini> mem
256 pages free
```

The shell runs inside the kernel. It owns at most one page at a time, so `free` needs no address. This keeps the exercise focused on how the kernel tracks memory and prevents the shell from freeing arbitrary addresses.

## Design choices

| Choice | Why it helps |
| --- | --- |
| 64-bit RISC-V on QEMU’s `virt` machine | A fixed virtual board makes boot and device behavior reproducible. The instruction set is small enough to follow the startup code. |
| OpenSBI firmware | The firmware starts the kernel in supervisor mode and provides timer services. We can focus on the kernel first. |
| Freestanding C with a little assembly | C handles drivers, memory, and commands. Assembly sets up the stack and saves registers when the CPU takes a trap. |
| One CPU, one address space, paging off | Physical addresses can be used directly. There is no scheduler or page table to debug while learning the basics. |
| Serial console with polled input | The terminal doubles as the display and keyboard. Timer interrupts still teach asynchronous execution. |

Use a RISC-V cross-compiler and linker, QEMU, Make, and optionally a RISC-V capable GDB. Keep the machine configuration in the Makefile. Target one CPU, 128 MiB of RAM, default OpenSBI firmware, and a terminal console. Make `make run` build and boot the kernel from a clean checkout.

## Build in five milestones

### 1. Reach C from the firmware

Write a linker script that places the kernel at the firmware’s expected entry address. In `boot.S`, establish a 16-byte-aligned stack, clear the zero-initialized data section, and call `kmain`. Keep the stack separate from the region being cleared. Write a single character to the serial port, then wait in a loop.

**Check** that a distinct `K` appears after the firmware output on every boot. Inspect the ELF entry point and locate the first C instruction in the disassembly.

### 2. Make failures visible

Add serial routines for strings and hexadecimal numbers. Install a supervisor trap entry that saves the interrupted registers and calls a C handler. For unexpected exceptions, print the cause, program counter, and trap value, then halt.

**Check** by deliberately executing a breakpoint instruction in a test build. Match the reported program counter to the instruction in the disassembly. Keep this test available for later debugging.

### 3. Count timer interrupts

Use the firmware timer interface to schedule a deadline. Enable supervisor timer interrupts only after the trap handler is ready. On each interrupt, increment a tick counter, schedule the next deadline, restore registers, and resume the interrupted code.

**Check** that the main loop can print increasing tick counts while continuing its own work. Keep serial output outside the interrupt handler. A tick counts a delivered interrupt, so avoid treating it as a precise wall clock.

### 4. Manage a small pool of physical pages

Reserve a page-aligned 1 MiB region in the linker script after the kernel data and stack. Divide it into 256 pages of 4 KiB each. Track ownership with a 32-byte bitmap. Allocate the first available page and reject misaligned, out-of-range, or already freed addresses.

**Check** that 256 allocations produce distinct aligned addresses and the next allocation fails cleanly. Release one page and confirm the next allocation returns it. After releasing all pages, verify that a second release fails and the free count stays at 256.

### 5. Put the pieces behind a prompt

Poll the serial port for input. Use a fixed-size line buffer, support backspace, and handle both carriage return and newline. Discard excess input through the end of an overlong line and report an error. Implement the five commands shown above.

**Check** by replaying the sample session. Try an empty line, an unknown command, two allocations in a row, and a release with no page held. Leave a line half typed for a few seconds, then finish it and confirm that ticks continued advancing.

## Suggested repository layout

```text
Makefile          Build, run, and test targets
linker.ld         Entry point, sections, stack, and page pool
arch/riscv/
  boot.S          Startup
  trap.S          Register save and restore
  timer.c         Firmware timer calls
kernel/
  main.c          Initialization and main loop
  trap.c          Interrupt dispatch and exception reports
  uart.c          Serial input and output
  pages.c         Page bitmap and allocator
  shell.c         Line editing and commands
tests/
  smoke.py        Boot QEMU, send commands, and check output
```

## Definition of done

A clean build reaches the prompt with `make run`. A bounded `make test` run checks the normal session, allocator edge cases, and a separate intentional breakpoint boot. Each failure leaves a serial log. Document the toolchain and the command to exit QEMU in the README.

Stop here for version one. The kernel has no isolation, persistent storage, or multitasking. For the next lesson, move one command into user mode and give it a single system call for printing. That makes the privilege boundary visible using a command you already understand.

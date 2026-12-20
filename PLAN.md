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

## MiniOS v1 — Build a kernel in five milestones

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

## MiniOS v1 completion criteria

A clean build reaches the prompt with `make run`. A bounded `make test` run checks the normal session, allocator edge cases, and a separate intentional breakpoint boot. Each failure leaves a serial log. Document the toolchain and the command to exit QEMU in the README.

## MiniOS v2 — Run independent programs

Keep the single-core QEMU setup, OpenSBI, freestanding C, and RISC-V assembly. By the end, the shell should run as an ordinary user program, launch other programs, and keep accepting commands while they share the CPU.

Keep the kernel shell as a test harness through milestone 14. Add each check below to the bounded QEMU tests and save the serial output on failure. Early on, use QEMU’s GDB stub with a RISC-V debugger to inspect the first privilege transition, then reuse it to trace page faults and context switches.

## Phase 1 — Privileges and memory isolation

### 6. Enter user mode

Start with a tiny program linked into the kernel image. Give it a separate stack, set `sepc` to its entry point, clear `sstatus.SPP`, and enter User mode with `sret`. Use `sscratch` to reach a trusted kernel stack on a user trap. Preserve the existing trap path for Supervisor mode. Until system calls exist, use a deliberate breakpoint to signal completion.

**Check** that a user breakpoint returns control to the kernel shell. Run a second program that tries to read `sstatus`. Confirm that the kernel reports an illegal instruction and can still accept commands. Memory remains shared until milestone 8.

### 7. Add system calls

Define a small calling convention for `ecall`. Put the call number in `a7`, arguments in `a0` onward, and the result in `a0`. Add user wrappers for `putchar`, `ticks`, and `exit`. Dispatch user calls separately from the kernel’s OpenSBI calls. Advance the saved program counter past a handled `ecall` before resuming the caller.

**Check** that a user program prints a greeting, reads the tick count, and exits with a status the shell can report. An unknown call should return an error and allow the next valid call to succeed.

### 8. Isolate memory with Sv39 paging

Use the physical page allocator to build three-level page tables. Map the kernel, trap entry, stacks, and UART before enabling translation with `satp`. Start with kernel identity mappings. Add user mappings with separate permissions for executable code and writable data. Implement mapping, unmapping, translation-cache invalidation, and page fault reporting.

**Check** that a user program can read and write its own data. In separate runs, try writing to code, reading kernel memory, and accessing an unmapped page. Report each fault and return to the shell. Verify that the allocator recovers the pages used by each run.

## Phase 2 — Processes and multitasking

### 9. Represent a process

Start with eight process slots. Track each process’s ID, state, page table, kernel stack, user trap frame, saved kernel context, and exit status. Implement creation, execution, exit, and cleanup. Run one process at a time until the scheduler is ready.

**Check** that two processes can store different values at the same virtual address. Fill the process table, confirm that another creation fails cleanly, then reclaim every slot and check the free page count against its starting value.

### 10. Switch processes cooperatively

Add a `yield` system call and a round-robin scheduler. Save the outgoing kernel context, select the next ready process, and restore its address space and context. Keep each process’s user registers in its own trap frame.

**Check** that two programs printing A and B and yielding after each character produce `ABABAB`. Give each a local counter and verify that it survives switches. When one exits, the other should finish normally.

### 11. Preempt running processes

Use the existing timer to enforce a time slice. Initially switch only when returning to user mode so a timer interrupt cannot suspend a kernel operation halfway through. Keep timer accounting separate from the decision to reschedule.

**Check** that two CPU-bound programs make progress without calling `yield`. Have each update a counter in its own memory and inspect both counters after several time slices. Verify that one program exiting leaves the other running.

### 12. Synchronize shared work and block for input

Demonstrate a lost update by deliberately yielding between a shared counter read and write. Protect shared state with short interrupt-safe critical sections and add a sleeping mutex or semaphore. Implement sleep and wakeup queues. Replace busy polling for terminal input with UART receive interrupts and a buffer that wakes blocked readers.

**Check** that the synchronized counter reaches the expected total. Block one process on input while another keeps counting. Send a character and verify that the reader wakes once and receives it. Test input arriving just before the reader sleeps.

## Phase 3 — Files and executable programs

### 13. Build a RAM filesystem

Store a small directory tree and file contents in memory. Give each process a file descriptor table. Implement `open`, `read`, `write`, and `close`. Validate user buffers across page boundaries before copying data. Release descriptors on exit.

**Check** that one process can write a file and another can read it. Open the same file twice and verify independent offsets. Test a missing path, a closed descriptor, and a buffer crossing into an unmapped page. Reboot to confirm files are volatile.

### 14. Load ELF executables

Build user programs separately with a small runtime and linker script. Package them in a RAM filesystem image under `/bin`. Load static RV64 ELF executables by validating headers and segment bounds, mapping loadable segments with appropriate permissions, zeroing uninitialized data, and setting up the user stack and entry point.

**Check** that a separately compiled `/bin/hello` runs and sees zero-initialized globals. Replace the program in the filesystem image without changing kernel code. Reject truncated files and invalid segment ranges without leaking pages or process slots.

### 15. Move the shell into user space

Boot `/bin/shell` as the first user process. Route terminal I/O and kernel services through system calls. Add directory listing, process creation and waiting, background execution with `&`, process listing, and termination. Preserve `ticks` and `mem`. Back `alloc` and `free` with a page mapped into the calling process and display its user virtual address.

**Check** by running the following session. Use the actual process ID reported at launch. Confirm that the prompt stays responsive, the background process disappears after termination, and its pages are reclaimed.

```text
mini> ls /bin
hello  counter  shell
mini> hello
Hello from user space!
mini> counter &
Started process 3
mini> ps
PID  STATE    NAME
1    RUNNING  shell
3    READY    counter
mini> kill 3
Process 3 terminated
```

## MiniOS v2 completion criteria

A clean `make run` boots into the user-space shell. A bounded `make test` verifies isolation, scheduling, file access, executable loading, and the interactive session. A fault in one user program leaves the shell and other processes running. Repeated launches and exits return memory and process slots to their starting levels.

Leave multiple cores, persistent disks, networking, graphics, USB, dynamic linking, and POSIX compatibility for later projects.

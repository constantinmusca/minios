# MiniOS

MiniOS is a freestanding RV64 kernel covering the first fourteen milestones of
[the learning plan](PLAN.md).

## Boot

Put Make, Clang with RISC-V support, ld.lld, and qemu-system-riscv64 with
OpenSBI on your PATH. On macOS, use upstream LLVM Clang for this build.

Run `make run`. After the OpenSBI banner and the boot marker `K`, look
for `MiniOS ready` and the `mini> ` prompt. Press **Ctrl+A**, release,
then press **x** to exit QEMU.

## Try the shell

| Command | Result |
| --- | --- |
| `help` | List the available commands. |
| `ticks` | Print the number of timer interrupts since startup in decimal. |
| `mem` | Show how many of the 256 pages are free. |
| `alloc` | Reserve one 4 KiB page and print its physical address. |
| `free` | Release the page held by the shell. |
| `save` | Run a user program that writes a greeting to `/home/note`. |
| `cat` | Run a separate program that reads and prints `/home/note`. |
| `fscheck` | Test file offsets, descriptor limits, and memory checks. Status 0 means success. |
| `sync` | Compare two increments with and without a sleeping semaphore. |
| `read` | Read one byte while another process counts. Type one key when prompted. |
| `preempt` | Watch two CPU-bound processes share the CPU without calling `yield()`. |
| `coop` | Run two programs that take turns printing A and B. |
| `hello` or `/bin/hello` | Load a static ELF and print a greeting and tick count from User mode, then report exit status 7. |
| `user` | Run a User-mode program that waits for a tick and finishes with a breakpoint. |
| `fault` | Attempt a privileged register read in User mode and report the fault. |
| `data` | Check that the user data page starts at zero, then write and read it. |
| `writecode` | Attempt to overwrite user code. |
| `kernel` | Attempt to read supervisor code from User mode. |
| `unmapped` | Attempt to read the guard page below the user stack. |

Try `mem`, `alloc`, `mem`, `free`, then `mem`. The count goes from 249 to
248 and back. The shell can hold one page at a time. A second allocation
or a release with no page held leaves the count unchanged.

Enter commands in lowercase without arguments. Backspace and Delete erase
the last character. Enter accepts CR, LF or CRLF. The buffer holds up to
63 printable ASCII characters plus a terminator. Longer lines are discarded
through the next line ending and produce a single error.

## Trace the handoff

Run `make inspect` with llvm-readelf and llvm-objdump on your PATH.
Check that the ELF entry matches `_start` at 0x80200000. Follow the stack
setup and the loop that clears .bss. This initializes the timer
counter to zero. The CPU uses
`stvec` to find `trap_entry` if a supervisor trap occurs. Boot then calls
`kmain`, which prints K through `uart_puts` and starts the timer
before entering `shell_run`.

## Follow a timer interrupt

The QEMU virt board has a 10 MHz time counter. In `arch/riscv/timer.c`,
`timer_start` reads it with `rdtime` and asks OpenSBI to deliver an
interrupt 1,000,000 counter units later (about 100 ms). It then enables
supervisor timer interrupts and the global supervisor interrupt flag.

On each timer interrupt, `trap_entry` saves the integer registers.
The C handler recognizes interrupt code 5, increments the tick count
and schedules the next deadline. A timer trap from Supervisor mode resumes
the interrupted kernel code. A trap from User mode also charges the running
process one tick. When the slice expires, the scheduler can run another
process before returning to the interrupted instruction with `sret`. The shell waits for UART receive interrupts. Type `ti`, pause for a few seconds, then finish `cks` and press
Enter. The counter keeps advancing while you type.

Ticks count delivered interrupts. Delayed handling shifts the next
deadline, so the count is only an approximate measure of elapsed time.

## Observe a lost update and a blocked reader

Run `sync`. Two processes each read the same kernel counter, yield, and
write their snapshot plus one. Both read zero in the first run. In the
second, the first process holds a one-permit semaphore across the yield.
The second sleeps until the first hands it the permit.

```text
mini> sync
unlocked = 1 of 2, wakeups = 0
semaphore = 2 of 2, wakeups = 1
```

Run `read`, wait for the blocked message and press **Q** without Enter.
Expect byte 81, one wakeup and a larger worker count. A byte already
buffered at the time of the read needs zero wakeups.

On QEMU virt, UART interrupt 10 reaches hart 0 through the PLIC supervisor
context. The handler drains incoming bytes into a 256-byte ring, waking
one queued reader per byte. It pauses receive interrupts while full.
The shell uses `wfi` when idle. A user reader sleeps in a FIFO queue
so the scheduler can run other tasks. On this single hart, masking
interrupts across the empty check and queue insertion prevents a lost
wakeup. Transmit still waits for the UART to accept each byte.

## Watch timer preemption

Run `preempt`. Two instances of `user_count` increment private counters
until the kernel sets their stop flags. Neither loop makes a system call.
The shell prints snapshots between rounds. Counts vary with host speed.

```text
mini> preempt
A ready  A = 90784397  B = 94091926
A ready  A = 183022979  B = 186640937
A exited  A = 183022980  B = 279556171
B exited
```

Each turn starts with a budget of two user-mode timer interrupts, roughly
200 ms at 10 Hz. The first turn can be shorter because the timer is already
running. After two rounds, the shell asks A to stop. A may finish an
increment before reading the flag. B runs for another slice, then the
shell stops B and reclaims both processes. Check `mem` to see the original
free count.

The timer driver handles tick accounting and rearming. In `kernel/trap.c`,
the saved `sstatus.SPP` bit tells the handler which mode was interrupted.
Only user ticks reach `process_tick` in `kernel/process.c`. An expired
slice uses the same context switch as a voluntary yield, leaving the
saved user PC unchanged.

## Watch cooperative scheduling

Run `coop` followed by `mem` with no shell page held.

```text
mini> coop
ABABAB
A = 13  B = 23
mini> mem
249 pages free
```

A and B start with local counters of 10 and 20. Each prints one letter,
increments its counter, calls `yield()` and checks the counter on return.
After A exits, B yields once more by itself. The shell displays their
exit statuses and reclaims both processes. Voluntary yields end a turn
early, even when the process has ticks left.

## Trace a user program

Run `user`, then `fault`, then `mem`. Both programs return to the shell.
In `make inspect`, compare the reported fault address to the instruction
that reads `sstatus` in `user_fault`.

In `arch/riscv/trap.S`, `user_enter` starts on the new process’s kernel
stack and stores its top in `sscratch`. It sets `sepc` to the
program entry, clears `sstatus.SPP`, selects a separate 4 KiB stack and
executes `sret`. On a user trap, the CPU enters Supervisor mode and the
entry code swaps back to the kernel stack before saving registers.
Timer interrupts and returning system calls resume the user program.
A breakpoint, fault or explicit exit returns to the scheduler.
In Supervisor mode, zero in `sscratch` tells the
trap entry to keep the current kernel stack.

## Load a user executable

Run `make build/hello.elf` and inspect it with `llvm-readelf -h -l build/hello.elf`.
The user linker script starts code at 0x400000. The runtime in `user/start.S`
calls `main` and passes its return value to `exit`. The greeting checks an
initialized global and zeroed storage spanning multiple pages before printing.

`kernel/ramfs.S` packages the standalone ELF in a read-only RAM filesystem
image. At boot `fs_init` registers it under `/bin/hello`. To replace it, edit
`user/hello.c` and run `make run` again. The build relinks the embedded image.
For a second example, `make build/alternate.elf` packages `tests/replacement.c`
at the same path. Boot that kernel with
`qemu-system-riscv64 -machine virt -smp 1 -m 128M -bios default -nographic -kernel build/alternate.elf`
and run `/bin/hello` to see B and status 42.

The shell accepts absolute executable paths. `kernel/elf.c` loads static,
little-endian RV64 LP64 executables with ordered, page-disjoint PT_LOAD
segments between the null page and the PLIC at 0x0c000000. Each segment
must be R, RX or RW. The entry must point into file-backed executable code.
Dynamic linking and TLS are unsupported. Each run gets private zeroed
pages, the segment bytes, and a fresh 4 KiB stack above an unmapped guard.
The loader flushes the instruction cache before the process becomes ready.
On failure or exit, the page-table teardown frees private ELF pages marked
with a software bit in the leaf entries.

## Try the system calls

Run `hello` at the prompt. The count varies with uptime.

```text
mini> hello
Hello from user space!
ticks = 19
exit status = 7
```

The wrappers in `user/lib.c` place the call number in `a7`, pass arguments
starting at `a0`, and execute `ecall`. Returning calls deliver a result in
`a0`. File calls pass user pointers and lengths through these registers.

| Number | Wrapper | Behavior |
| --- | --- | --- |
| 1 | `putchar(c)` | Print and return the low byte of `c`. |
| 2 | `ticks()` | Return the 64-bit timer interrupt count. |
| 3 | `exit(status)` | End the run and return the low eight bits of the status to the shell. |
| 4 | `yield()` | Give up the current turn and resume after the call on the next turn. |
| 5 | `getchar()` | Block until one input byte is available. |
| 6 | Demo increment | Yield between reading and writing the shared counter, optionally holding a semaphore. |
| 7 | `open(path, flags)` | Open an existing file or create one with `O_CREATE`. |
| 8 | `read(fd, dst, count)` | Return the bytes read, or zero at end of file. |
| 9 | `write(fd, src, count)` | Write at the current offset and return the byte count. |
| 10 | `close(fd)` | Release the descriptor and return zero. |

The demo first checks that unknown call 999 returns -1. It exits with
status 1 if that check fails. Status 7 demonstrates a successful nonzero
return to the shell.

In `kernel/trap.c`, exception code 8 identifies a user environment call.
The handler updates the saved registers and advances `sepc` by four bytes
for returning calls, including unknown calls. Supervisor calls to OpenSBI
use a separate firmware path.

## Share a file between processes

Try these commands after a fresh boot. Each command launches a new process.

```text
mini> cat
/home/note not found
mini> save
exit status = 0
mini> cat
Hello from RAM!
mini> fscheck
exit status = 0
```

The writer leaves its descriptor open. Process exit closes it, while the
file remains in RAM until reboot. Run `cat` again after restarting QEMU
to confirm the file is gone.

The root directory contains `/home`, `/tmp` and `/bin`. Files can live in
any of these directories or directly under `/`. Paths are absolute, with
up to 63 bytes total and 31 bytes per component. The kernel reserves
16 file slots. Writable files hold up to 4096 bytes each in BSS. Packaged
files occupy slots but read directly from the image and may be larger. Each process has
eight descriptors. Opening the same file twice gives two offsets starting
at zero. Opening with `O_CREATE` preserves an existing file's contents.

Errors return -1. Reads can be short at EOF. Transfers are limited to
4096 bytes and writes that would exceed capacity fail without changing
the file. The kernel walks the caller's Sv39 mappings without allocating
pages, checking the complete transfer range before copying. It enables
supervisor access to user pages only during the copy. File operations
run without yielding on this single hart.

## Explore Sv39 paging

In `kernel/vm.c`, `vm_init` builds three levels of page tables with 4 KiB
leaves. The kernel, trap entry, kernel stack, page pool, UART and PLIC use
supervisor-only identity mappings. Seven pages stay allocated for the root
and lower-level tables. This leaves 249 pages free at boot.

Each process has a private Sv39 root. For built-in demos, user code and constants map the
same physical image as other processes, with read/execute and read-only
permissions respectively. The writable user data and stack pages are
private, zeroed and non-executable. A guard page separates them.

Run `data` and expect status 0. Then try `writecode`, `kernel` and
`unmapped` separately. Each report gives the faulting memory address
(`stval`) and instruction address (`sepc`). Check `mem` after each run.
The free count should match the count before the command.

## Follow a process through the table

The round-robin scheduler in `kernel/process.c` visits each READY slot
once per pass. If only BLOCKED slots remain, it waits for an interrupt.
A wakeup moves one waiter back to READY.

1. `process_create` assigns a PID and prepares a READY process. A built-in demo
   uses seven page-table pages, one user data page, one user
   stack page and one kernel stack page.
2. `process_run` marks the slot RUNNING, switches `satp`, flushes
   translations and restores the kernel context. A fresh context enters
   `user_enter`. A suspended context continues inside its yield or timer trap.
3. Yield and timer preemption both mark the process READY. Only yield
   advances the saved user PC past `ecall`. `arch/riscv/switch.S` saves the kernel return address,
   stack pointer, callee-saved registers and supervisor status, then restores
   the scheduler context. User registers stay on the private kernel stack.
4. Exit or a fault marks the process EXITED. The scheduler switches back
   to the kernel page table before another process runs. The caller reads
   the status and calls `process_reap` to release the slot and pages.

The diagnostic boot in `make test` exercises all eight slots twice. Each
program writes a PID-dependent value at the same virtual address. The
test checks all eight physical pages before cleanup, rejects a ninth
creation and verifies recovery from a partially allocated address space.
It also tests rollback when the second launch fails and checks three
programs producing `ABBABBABB` in round-robin order.

## Investigate a supervisor breakpoint

Run `make breakpoint` to boot a separate kernel that executes `ebreak`
after printing K. The trap entry saves all writable integer registers on
the kernel stack before calling the C handler. Unexpected supervisor traps halt
the kernel after printing three hexadecimal values.

| Register | Meaning |
| --- | --- |
| `scause` | Reason for the trap. A breakpoint has code 3. |
| `sepc` | Address of the instruction that triggered the exception. |
| `stval` | Extra information supplied by the CPU. For a breakpoint this can be zero or the instruction address. |

Exit QEMU and run `llvm-objdump -d build/breakpoint.elf | grep ebreak`.
The `ebreak` in `kmain` should match `sepc`.

## Allocate physical pages

Run `make inspect` and find `.pages` after `.stack`. The linker reserves
1 MiB aligned to 4096 bytes. The kernel accesses the pool through its
identity mapping.

In `kernel/pages.c`, one bit per page in a 32-byte bitmap tracks the 256
pages. Boot clears the bitmap with the rest of `.bss`. Use the functions
in `kernel/pages.h` from the main loop, outside interrupt handlers.

- `page_alloc()` returns the lowest free page or `NULL` when full. A reused
  page can still contain data from its previous allocation.
- `page_free(page)` returns false for a misaligned address, an address
  outside the pool, or a page that is already free.
- `pages_free_count()` returns the number of available pages.

## Run the tests

Run `make test` with Python 3, llvm-nm and llvm-objdump. The shell session has a
10-second timeout. The reader test also has a 10-second timeout. The breakpoint boot runs for two seconds. Logs are
written under `build/`.

| Log | Check |
| --- | --- |
| `alternate.log` | A replacement ELF runs at the same path. |
| `kernel.reboot.log` | A fresh boot cannot open the previously saved note. |
| `kernel.log` | File sharing, offsets, user buffer checks, timer preemption, cooperative scheduling, page permissions and cleanup, system calls, user-mode completion and fault recovery, timer progress during input, line editing, overflow recovery and command errors. |
| `breakpoint.log` | The reported breakpoint matches the disassembly. |
| `pages.log` | A separate test kernel fills the pool before enabling paging, checks both ends of each page, tests exhaustion, invalid frees and reuse, then verifies all 256 pages are free. After paging starts it checks invalid ELF images, every loader allocation failure, process cleanup and wakes two blocked readers with X and Y. |

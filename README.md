# MiniOS

MiniOS is a freestanding RV64 kernel covering all fifteen milestones of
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
| `alloc` | Map one zeroed 4 KiB page and print its user virtual address. |
| `free` | Release the page held by the shell. |
| `save` | Run a user program that writes a greeting to `/home/note`. |
| `cat` | Run a separate program that reads and prints `/home/note`. |
| `fscheck` | Test file offsets, descriptor limits, and memory checks. Status 0 means success. |
| `ls` or `ls /bin` | List the root or a named directory. |
| `hello` or `/bin/hello` | Run an ELF in the foreground and wait for its greeting. |
| `counter &` | Start a silent background counter and print its PID. |
| `ps` | List process IDs, states and names. |
| `kill 3` | Stop a background child. Use the actual PID from launch or `ps`. |
| `user` | Run a User-mode program that waits for a tick and finishes with a breakpoint. |
| `fault` | Attempt a privileged register read in User mode and report the fault. |
| `data` | Check that the user data page starts at zero, then write and read it. |
| `writecode` | Attempt to overwrite user code. |
| `kernel` | Attempt to read supervisor code from User mode. |
| `unmapped` | Attempt to read the guard page below the user stack. |

Try this on a fresh boot. PIDs increase with every successful launch.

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

Compare `mem` before launch, while the worker runs and after termination.
Run `fault` while the counter runs to check that both survive a child fault.
Then try `alloc`, `mem`, `free`, `mem`. The count drops by one and recovers.
The shell touches both ends of the page through the returned user address.
The mapping uses a spare leaf below the stack guard. The kernel flushes
translations on both map and unmap and reclaims outstanding pages on exit.

Commands accept one directory or PID where shown. Executables resolve
under `/bin` or by absolute path. A trailing `&` starts a detached job.
The shell requires it for the continuous counter and prevents nested shells.
Background jobs can write to the terminal but cannot read it or spawn children.

Backspace and Delete erase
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
before launching `/bin/shell` as PID 1 and calling `schedule`. The command
loop lives in `user/shell.c`. It uses `getchar` and `putchar` system calls.
The scheduler uses `wfi` when all live processes are blocked.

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

## Observe scheduling in the diagnostic boot

Run `make test` and inspect `build/pages.log`. The earlier `coop`, `sync`,
`preempt` and `read` demonstrations run in the test kernel, where the
test harness can inspect physical pages and control scheduler rounds.

- Cooperative workers yield between letters and print `ABABAB`.
- Two increments yield between reading and writing a shared value. The
  unlocked run loses an update. The semaphore run reaches two with one wakeup.
- Two CPU-bound workers never yield. Timer preemption lets both advance.
  After two rounds the test stops A and verifies that B keeps counting.
- A reader sleeps on the UART queue while another worker runs. The harness
  sends Q and Z together. Q wakes the reader once and Z is already buffered
  for the next reader. The empty check and queue insertion mask interrupts.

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

Run `hello` at the prompt. Use `ticks` separately to inspect uptime.

```text
mini> hello
Hello from user space!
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
| 11 | `spawn(path, background)` | Launch an ELF. Return its PID, -1 for invalid input or missing file, or -2 for a launch failure. |
| 12 | `wait(pid)` | Block for one foreground child, collect its status and release its resources. |
| 13 | `kill(pid)` | Stop and reclaim a background child of the caller. |
| 14 | `ps(index, info)` | Copy one PID, state and name into user memory. |
| 15 | `list(path, index, name)` | Copy one directory entry into user memory. |
| 16 | `mem()` | Count free physical pages. |
| 17 | `alloc_page()` | Map one private user page and return its address. |
| 18 | `free_page()` | Unmap the page and return its former address. |
| 19 | Demo launch | Start an allowlisted built-in test by name in a separate process. |

The greeting program checks that unknown call 999 returns -1. Successful
foreground ELFs return silently. The alternate ELF exercises invalid user
pointers, page reuse and automatic cleanup, then prints B and returns 42.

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
and lower-level tables. This leaves 249 pages free before the shell starts.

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
   A foreground exit wakes the parent waiting on that PID. A detached
   exit is reaped automatically after switching off its kernel stack.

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
| `kernel.log` | User shell session, process table exhaustion and reuse, file sharing, offsets, user buffer checks, page permissions and cleanup, system calls, user-mode completion and fault recovery, timer progress during input, line editing, overflow recovery and command errors. |
| `breakpoint.log` | The reported breakpoint matches the disassembly. |
| `pages.log` | A separate test kernel fills the pool before enabling paging, checks both ends of each page, tests exhaustion, invalid frees and reuse, then verifies all 256 pages are free. After paging starts it checks invalid ELF images, every loader allocation failure, process cleanup, cooperative scheduling, timer preemption, semaphore wakeups and UART readers. |

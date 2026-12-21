# MiniOS

MiniOS is a freestanding RV64 kernel covering the first nine milestones of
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
| `hello` | Print a greeting and tick count from User mode, then report exit status 7. |
| `user` | Run a User-mode program that waits for a tick and finishes with a breakpoint. |
| `fault` | Attempt a privileged register read in User mode and report the fault. |
| `data` | Check that the user data page starts at zero, then write and read it. |
| `writecode` | Attempt to overwrite user code. |
| `kernel` | Attempt to read supervisor code from User mode. |
| `unmapped` | Attempt to read the guard page below the user stack. |

Try `mem`, `alloc`, `mem`, `free`, then `mem`. The count goes from 251 to
250 and back. The shell can hold one page at a time. A second allocation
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
and schedules the next deadline. Assembly restores the registers and
uses `sret` to resume execution. The shell polls the UART with interrupts
enabled. Type `ti`, pause for a few seconds, then finish `cks` and press
Enter. The counter keeps advancing while you type.

Ticks count delivered interrupts. Delayed handling shifts the next
deadline, so the count is only an approximate measure of elapsed time.

## Trace a user program

Run `user`, then `fault`, then `mem`. Both programs return to the shell.
In `make inspect`, compare the reported fault address to the instruction
that reads `sstatus` in `user_fault`.

In `arch/riscv/trap.S`, `user_enter` saves the shell registers on the process’s
kernel stack and stores the context pointer in `sscratch`. It sets `sepc` to the
program entry, clears `sstatus.SPP`, selects a separate 4 KiB stack and
executes `sret`. On a user trap, the CPU enters Supervisor mode and the
entry code swaps back to the kernel stack before saving registers.
Timer interrupts and returning system calls resume the user program.
A breakpoint, fault or explicit exit restores the shell. In Supervisor mode, zero in `sscratch` tells the
trap entry to keep the current kernel stack.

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
`a0`. The user program passes individual bytes to the kernel, so no user
pointers cross this interface.

| Number | Wrapper | Behavior |
| --- | --- | --- |
| 1 | `putchar(c)` | Print and return the low byte of `c`. |
| 2 | `ticks()` | Return the 64-bit timer interrupt count. |
| 3 | `exit(status)` | End the run and return the low eight bits of the status to the shell. |

The demo first checks that unknown call 999 returns -1. It exits with
status 1 if that check fails. Status 7 demonstrates a successful nonzero
return to the shell.

In `kernel/trap.c`, exception code 8 identifies a user environment call.
The handler updates the saved registers and advances `sepc` by four bytes
for returning calls, including unknown calls. Supervisor calls to OpenSBI
use a separate firmware path.

## Explore Sv39 paging

In `kernel/vm.c`, `vm_init` builds three levels of page tables with 4 KiB
leaves. The kernel, trap entry, kernel stack, page pool and UART use
supervisor-only identity mappings. Five pages stay allocated for the root
and two pairs of lower-level tables. This leaves 251 pages free at boot.

Each process has a private Sv39 root. Its user code and constants map the
same physical image as other processes, with read/execute and read-only
permissions respectively. The writable user data and stack pages are
private, zeroed and non-executable. A guard page separates them.

Run `data` and expect status 0. Then try `writecode`, `kernel` and
`unmapped` separately. Each report gives the faulting memory address
(`stval`) and instruction address (`sepc`). Check `mem` after each run.
The free count should match the count before the command.

## Follow a process through the table

The kernel shell launches one program at a time through `user_run` in
`kernel/process.c`. Each of eight slots follows this lifecycle.

1. `process_create` assigns a PID and prepares a READY process. Each slot
   currently uses five page-table pages, one user data page, one user
   stack page and one kernel stack page.
2. `process_run` marks it RUNNING, switches `satp`, flushes translations,
   and enters User mode. The top of its kernel stack holds the saved
   supervisor context and user trap frame. Slot zero holds the user PC.
3. An exit, breakpoint or fault returns to the shell continuation. The
   kernel restores its own page table and records the EXITED state and
   status. The address space stays alive until `process_reap` frees the
   private pages and returns the slot to UNUSED.

The diagnostic boot in `make test` exercises all eight slots twice. Each
program writes a PID-dependent value at the same virtual address. The
test checks all eight physical pages before cleanup, rejects a ninth
creation and verifies recovery from a partially allocated address space.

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
10-second timeout. Each diagnostic boot runs for two seconds. Logs are
written under `build/`.

| Log | Check |
| --- | --- |
| `kernel.log` | Page permissions and cleanup, system calls, user-mode completion and fault recovery, timer progress during input, line editing, overflow recovery and command errors. |
| `breakpoint.log` | The reported breakpoint matches the disassembly. |
| `pages.log` | A separate test kernel fills the pool before enabling paging, checks both ends of each page, tests exhaustion, invalid frees and reuse, then verifies all 256 pages are free. After paging starts it runs the process tests. |

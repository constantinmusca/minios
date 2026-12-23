"""Exercise timer, breakpoint and physical page allocation in QEMU."""
import re
import select
import time
import subprocess
import sys
from pathlib import Path

normal, breakpoint_elf, pages_elf, alternate, *qemu = sys.argv[1:]


def boot(elf):
    log = Path(elf).with_suffix(".log")
    with log.open("wb") as output:
        with subprocess.Popen([*qemu, "-kernel", elf], stdin=subprocess.DEVNULL,
                              stdout=output, stderr=subprocess.STDOUT) as vm:
            try:
                vm.wait(timeout=2)
                sys.exit(f"QEMU exited early, see {log}")
            except subprocess.TimeoutExpired:
                # A successful boot stays in the kernel wait loop.
                vm.kill()
    return log.read_text(errors="replace")


def instruction_pc(elf, function, instruction):
    listing = subprocess.check_output(["llvm-objdump", "-d", elf], text=True)
    # Keep compiler-generated local labels inside the function.
    body = listing.split(f"<{function}>:\n", 1)[1]
    body = re.split(r"^[0-9a-f]+ <[^.]", body, maxsplit=1, flags=re.M)[0]
    address, = re.findall(rf"^\s*([0-9a-f]+):.*\b{instruction}\b", body, re.M)
    return int(address, 16)


def interactive_boot(vm, log, *, pages=False, reboot=False, replacement=False):
    deadline = time.monotonic() + 10

    def expect(suffix):
        data = bytearray()
        while not data.endswith(suffix):
            timeout = deadline - time.monotonic()
            if timeout <= 0 or not select.select([vm.stdout], [], [], timeout)[0]:
                sys.exit(f"Timeout waiting for {suffix!r}, see {log.name}")
            chunk = vm.stdout.read(4096)
            if not chunk:
                sys.exit(f"Shell exited early, see {log.name}")
            log.write(chunk)
            data.extend(chunk)
        return data.decode().replace("\r\n", "\n")

    prompt = b"mini> "
    if pages:
        output = expect(b"Readers blocked\r\n")
        vm.stdin.write(b"XY")
        return output + expect(prompt)

    expect(b"K\r\nMiniOS ready\r\n" + prompt)

    def command(keys, reply="", echo=None):
        vm.stdin.write(keys.encode())
        output = expect(prompt)
        if echo is None:
            echo = keys.rstrip("\r\n")
        pattern = re.escape(echo) + "\n" + (reply + "\n" if reply else "") + "mini> "
        match = re.fullmatch(pattern, output)
        if not match:
            sys.exit(f"Unexpected reply to {keys!r}: {output!r}, see {log.name}")
        return match

    if replacement:
        command("/bin/hello\n", r"B\nexit status = 42")
        print("Replacement /bin/hello passed")
        return
    command("cat\n", "/home/note not found")
    if reboot:
        print("Fresh QEMU boot confirmed RAM file disappeared")
        return
    command("/bin/hello\n", r"Hello from user space!\nticks = \d+\nexit status = 7")
    command("/bin/missing\n", "executable not found")
    command("save\n", "exit status = 0")
    command("cat\n", "Hello from RAM!")
    for _ in range(2):
        command("fscheck\n", "exit status = 0")
    command("cat\n", "Hello from RAM!")
    print("RAM file sharing, offsets, invalid buffers and descriptor reuse passed")
    command("help\r\n", "help  ticks  mem  alloc  free  user  fault  hello  data  writecode  kernel  unmapped  coop  preempt  sync  read  save  cat  fscheck")
    for _ in range(2):
        command("sync\n", r"unlocked = 1 of 2, wakeups = 0\nsemaphore = 2 of 2, wakeups = 1")

    vm.stdin.write(b"read\n")
    blocked = expect(b"reader blocked, type one key\r\n")
    initial = int(re.search(r"counter = (\d+)", blocked)[1])
    vm.stdin.write(b"Q")
    response = expect(prompt)
    received = re.fullmatch(r"byte = 81, wakeups = 1, counter = (\d+)\nmini> ", response)
    if not received or int(received[1]) <= initial:
        sys.exit(f"Blocking read or worker progress failed, see {log.name}")
    command("read\nZ", r"byte = 90, wakeups = 0, counter = [1-9]\d*", echo="read")
    command("mem\n", "249 pages free")
    print("Semaphore, blocked reader and early input passed")
    start = int(command("ticks\n", r"(\d+)")[1])
    counts = command("preempt\n", r"A ready  A = (\d+)  B = (\d+)\n"
                                  r"A ready  A = (\d+)  B = (\d+)\n"
                                  r"A exited  A = (\d+)  B = (\d+)\nB exited")
    a1, b1, a2, b2, a3, b3 = map(int, counts.groups())
    end = int(command("ticks\n", r"(\d+)")[1])
    if not (0 < a1 < a2 <= a3 and 0 < b1 < b2 < b3 and end - start >= 10):
        sys.exit(f"Expected five two-tick slices and independent progress, see {log.name}")
    command("mem\n", "249 pages free")
    print("Timer preemption passed, B advanced after A exited")
    for _ in range(2):
        command("coop\n", r"ABABAB\nA = 13  B = 23")
        command("mem\n", "249 pages free")
    symbols = subprocess.check_output(["llvm-nm", normal], text=True)
    def address_of(name):
        return int(re.search(rf"^([0-9a-f]+) . {name}$", symbols, re.M)[1], 16)

    for _ in range(2):
        command("data\n", "exit status = 0")
        command("mem\n", "249 pages free")
        for cmd, kind, symbol in [
            ("writecode", "store", "__user_text"),
            ("kernel", "load", "__kernel_text"),
            ("unmapped", "load", "__user_guard"),
        ]:
            command(cmd + "\n", rf"{kind} page fault at 0x{address_of(symbol):016x} pc 0x[0-9a-f]{{16}}")
            command("mem\n", "249 pages free")
    fault_pc = instruction_pc(normal, "user_fault", r"csrr\s+zero,\s*sstatus")
    for _ in range(2):
        command("user\n", "user breakpoint: completed")
        command("fault\n", f"user fault: illegal instruction at 0x{fault_pc:016x}")
        low = int(command("ticks\n", r"(\d+)")[1])
        hello = command("hello\n", r"Hello from user space!\nticks = (\d+)\nexit status = 7")
        high = int(command("ticks\n", r"(\d+)")[1])
        if not low <= int(hello[1]) <= high:
            sys.exit(f"Invalid user tick count, see {log.name}")
        command("mem\n", "249 pages free")
    before = int(command("ticks\n", r"(\d+)")[1])
    vm.stdin.write(b"ti")
    expect(b"ti")
    time.sleep(2)
    after = int(command("cks\r", r"(\d+)")[1])
    if after <= before:
        sys.exit(f"Timer stalled during input, see {log.name}")

    command("mem\n", "249 pages free")
    address = command("alloc\r", r"allocated (0x[0-9a-f]+)")[1]
    command("alloc\n", "page already held")
    command("mem\n", "248 pages free")
    command("data\n", "exit status = 0")
    command("kernel\n", r"load page fault at 0x[0-9a-f]{16} pc 0x[0-9a-f]{16}")
    command("mem\n", "248 pages free")
    command("free\n", "released " + address)
    command("free\n", "no page held")
    command("mem\n", "249 pages free")
    command("\n")
    command("bad\n", "unknown command")
    for erase in ("\b", "\x7f"):
        command(erase + "mex" + erase + "m\r", "249 pages free", "mex\b \bm")
    command("x" * 63 + "\n", "unknown command")
    command("x" * 64 + "alloc\n", "line too long", "x" * 63)
    command("mem\n", "249 pages free")
    print(f"Shell passed, ticks advanced from {before} to {after} during input")


def session(elf, callback, suffix=".log"):
    with Path(elf).with_suffix(suffix).open("wb") as log:
        with subprocess.Popen([*qemu, "-kernel", elf], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0) as vm:
            try:
                return callback(vm, log)
            finally:
                vm.kill()


session(normal, interactive_boot)
session(alternate, lambda vm, log: interactive_boot(vm, log, replacement=True))
session(normal, lambda vm, log: interactive_boot(vm, log, reboot=True), ".reboot.log")

pc = instruction_pc(breakpoint_elf, "kmain", "ebreak")
report = (rf"\nK\nFatal supervisor trap\nscause = 0x0000000000000003\n"
          rf"sepc   = 0x{pc:016x}\nstval  = 0x[0-9a-f]{{16}}\nHalted\n\Z")
if not re.search(report, boot(breakpoint_elf)):
    sys.exit(f"Expected breakpoint at {pc:#x}, see build/breakpoint.log")
print(f"Breakpoint passed, sepc matches ebreak at {pc:#x}")

output = session(pages_elf, lambda vm, log: interactive_boot(vm, log, pages=True))
if "ELF tests passed" not in output:
    sys.exit("ELF tests failed, see build/pages.log")
print("ELF validation and allocation failure cleanup passed")
if "\nK\nPage tests passed\n" not in output or "Fatal" in output:
    sys.exit("Page tests failed, see build/pages.log")
if "\nABBABBABB\nReaders blocked\nProcess tests passed\nMiniOS ready\n" not in output:
    sys.exit("Process tests failed, see build/pages.log")
print("Page allocation, process isolation, cleanup and two blocked readers passed")

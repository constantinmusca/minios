"""Exercise timer, breakpoint and physical page allocation in QEMU."""
import re
import subprocess
import sys
from pathlib import Path

normal, breakpoint_elf, pages_elf, *qemu = sys.argv[1:]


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


output = boot(normal)
if "\nK\n" not in output or "Fatal" in output:
    sys.exit("Unexpected normal boot, see build/kernel.log")
counts = [int(n, 16) for n in re.findall(r"^ticks = 0x([0-9a-f]{16})$", output, re.M)]
if len(counts) < 3 or counts[0] == 0 or any(a >= b for a, b in zip(counts, counts[1:])):
    sys.exit("Expected increasing ticks, see build/kernel.log")
print(f"Normal boot passed, {len(counts)} increasing tick reports")

disassembly = subprocess.check_output(["llvm-objdump", "-d", breakpoint_elf], text=True)
address, = re.findall(r"^\s*([0-9a-f]+):.*\bebreak\b", disassembly, re.M)
pc = int(address, 16)
report = (rf"\nK\nFatal supervisor trap\nscause = 0x0000000000000003\n"
          rf"sepc   = 0x{pc:016x}\nstval  = 0x[0-9a-f]{{16}}\nHalted\n\Z")
if not re.search(report, boot(breakpoint_elf)):
    sys.exit(f"Expected breakpoint at {pc:#x}, see build/breakpoint.log")
print(f"Breakpoint passed, sepc matches ebreak at {pc:#x}")

output = boot(pages_elf)
if "\nK\nPage tests passed\n" not in output or "Fatal" in output:
    sys.exit("Page tests failed, see build/pages.log")
print("Page allocation tests passed")

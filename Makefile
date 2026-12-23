CLANG ?= clang
QEMU ?= qemu-system-riscv64
KERNEL := build/kernel.elf
BREAKPOINT := build/breakpoint.elf
PAGES := build/pages.elf
REPLACEMENT := build/alternate.elf
SOURCES := kernel/elf.c arch/riscv/boot.S arch/riscv/trap.S arch/riscv/switch.S arch/riscv/timer.c build/demo.o build/lib.o \
           kernel/fs.c kernel/sync.c kernel/process.c kernel/vm.c kernel/main.c kernel/uart.c kernel/trap.c kernel/pages.c
FLAGS := --target=riscv64-unknown-elf -march=rv64imac -mabi=lp64 \
         -mcmodel=medany -msmall-data-limit=0 -Iarch/riscv -ffreestanding -nostdlib \
         -Wall -Wextra -Werror -O2 -g
QEMU_FLAGS := -machine virt -smp 1 -m 128M -bios default -nographic

.PHONY: all run breakpoint test inspect clean
all: $(KERNEL)

build/%.o: user/%.c user/lib.h arch/riscv/syscall.h arch/riscv/user.h Makefile
	mkdir -p build
	$(CLANG) $(filter-out -nostdlib,$(FLAGS)) -c $< -o $@

build/replacement.elf: tests/replacement.c
build/hello.elf: user/hello.c
build/counter.elf: user/counter.c
build/shell.elf: user/shell.c
build/hello.elf build/counter.elf build/shell.elf build/replacement.elf: user/start.S user/lib.c user/lib.h arch/riscv/syscall.h user/linker.ld Makefile
	mkdir -p build
	$(CLANG) $(FLAGS) -Iuser -fuse-ld=lld -Wl,-T,user/linker.ld,-s,--no-relax $(filter %.S %.c,$^) -o $@

build/%.ramfs.o: build/%.elf build/shell.elf build/counter.elf kernel/ramfs.S Makefile
	$(CLANG) $(filter-out -nostdlib,$(FLAGS)) -DHELLO_PATH=$< -c kernel/ramfs.S -o $@

$(REPLACEMENT): build/replacement.ramfs.o
$(KERNEL) $(BREAKPOINT) $(PAGES): build/hello.ramfs.o
$(PAGES): FLAGS += -DTEST_PAGES -Ikernel
$(PAGES): tests/pages.c
$(BREAKPOINT): FLAGS += -DTEST_BREAKPOINT
$(KERNEL) $(BREAKPOINT) $(PAGES) $(REPLACEMENT): $(SOURCES) kernel/elf.h kernel/fs.h kernel/irq.h kernel/sync.h arch/riscv/plic.h kernel/process.h kernel/vm.h kernel/pages.h kernel/uart.h arch/riscv/timer.h arch/riscv/user.h arch/riscv/syscall.h user/lib.h linker.ld Makefile
	mkdir -p build
	$(CLANG) $(FLAGS) -fuse-ld=lld -Wl,-T,linker.ld $(filter %.S %.c %.o,$^) -o $@

run: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL)

breakpoint: $(BREAKPOINT)
	$(QEMU) $(QEMU_FLAGS) -kernel $(BREAKPOINT)

test: $(KERNEL) $(BREAKPOINT) $(PAGES) $(REPLACEMENT)
	python3 tests/smoke.py $(KERNEL) $(BREAKPOINT) $(PAGES) $(REPLACEMENT) $(QEMU) $(QEMU_FLAGS)

inspect: $(KERNEL)
	llvm-readelf -h -S $(KERNEL)
	llvm-objdump -d $(KERNEL)

clean:
	rm -f build/shell.elf build/counter.elf build/hello.ramfs.o build/replacement.ramfs.o build/hello.elf build/replacement.elf build/demo.o build/lib.o $(KERNEL) $(BREAKPOINT) $(PAGES) $(REPLACEMENT)

# Makefile — build kernel + bootloader floppy and run in Bochs

CC      = /c/Users/User/LLVM/bin/clang
AS      = /mingw64/bin/nasm
LD      = /c/Users/User/LLVM/bin/ld.lld
OBJCOPY = /c/Users/User/LLVM/bin/llvm-objcopy
BOCHS   = "/c/Program Files/Bochs-3.1/bochs.exe"
BASH    = /usr/bin/bash
export PATH := /mingw64/bin:/usr/bin:$(PATH)

TARGET_TRIPLE = i386-pc-none-elf

CFLAGS  = --target=$(TARGET_TRIPLE) -m32 -ffreestanding -fno-pic \
          -fno-stack-protector -fno-builtin -Wall -Wextra -O2 \
          -mno-sse -mno-sse2 -mgeneral-regs-only -c
ASFLAGS = -f elf32
LDFLAGS = -T linker.ld -m elf_i386 -nostdlib --nmagic

OBJS    = boot.o kernel.o idt.o isr.o irq.o pit.o isr_stub.o pmm.o vmm.o gdt.o process.o context_switch.o process_entry.o syscall.o user_mode_entry.o prog_counter.o prog_echo.o prog_hang.o
KERNEL_ELF = kernel.elf
KERNEL_BIN = kernel.bin
BOOTSECT = bootsect.bin
FLOPPY  = os.img

all: $(FLOPPY)

# Kernel object files
boot.o: boot.s
	$(AS) $(ASFLAGS) $< -o $@

kernel.o: kernel.c idt.h irq.h pit.h pmm.h vmm.h gdt.h process.h
	$(CC) $(CFLAGS) $< -o $@

idt.o: idt.c idt.h
	$(CC) $(CFLAGS) $< -o $@

isr.o: isr.c idt.h irq.h vmm.h
	$(CC) $(CFLAGS) $< -o $@

irq.o: irq.c idt.h irq.h
	$(CC) $(CFLAGS) $< -o $@

pit.o: pit.c pit.h irq.h idt.h
	$(CC) $(CFLAGS) $< -o $@

pmm.o: pmm.c pmm.h idt.h
	$(CC) $(CFLAGS) $< -o $@

vmm.o: vmm.c vmm.h pmm.h idt.h
	$(CC) $(CFLAGS) $< -o $@

gdt.o: gdt.c gdt.h idt.h
	$(CC) $(CFLAGS) $< -o $@

process.o: process.c process.h pmm.h vmm.h idt.h
	$(CC) $(CFLAGS) $< -o $@

context_switch.o: context_switch.s
	$(AS) $(ASFLAGS) $< -o $@

process_entry.o: process_entry.s
	$(AS) $(ASFLAGS) $< -o $@

user_mode_entry.o: user_mode_entry.s
	$(AS) $(ASFLAGS) $< -o $@

prog_counter.o: prog_counter.s
	$(AS) $(ASFLAGS) $< -o $@

prog_echo.o: prog_echo.s
	$(AS) $(ASFLAGS) $< -o $@

prog_hang.o: prog_hang.s
	$(AS) $(ASFLAGS) $< -o $@

syscall.o: syscall.c syscall.h process.h pit.h pmm.h vmm.h idt.h
	$(CC) $(CFLAGS) $< -o $@

isr_stub.o: isr_stub.s
	$(AS) $(ASFLAGS) $< -o $@

$(KERNEL_ELF): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

# Convert ELF to flat binary (strip headers, extract loadable content)
$(KERNEL_BIN): $(KERNEL_ELF)
	$(OBJCOPY) -O binary $< $@

# Bootloader (flat binary, must be exactly 512 bytes)
$(BOOTSECT): bootsect.s
	$(AS) -f bin $< -o $@

# Floppy image = bootloader (sector 0) + kernel (sector 1+), padded to 1.44MB
# NOTE: keep kernel.bin under SECTORS_TO_LOAD*512 (350*512=179200). Checked in CI/PowerShell.
$(FLOPPY): $(BOOTSECT) $(KERNEL_BIN)
	$(BASH) -c "cat $(BOOTSECT) $(KERNEL_BIN) > $(FLOPPY) && truncate -s 1474560 $(FLOPPY) 2>/dev/null; if [ ! -f /usr/bin/truncate ]; then dd if=/dev/zero of=$(FLOPPY) bs=1 count=1 seek=1474559 conv=notrunc 2>/dev/null; fi"

run: $(FLOPPY)
	$(BOCHS) -q -f bochsrc.txt

clean:
	rm -f $(OBJS) $(KERNEL_ELF) $(KERNEL_BIN) $(BOOTSECT) $(FLOPPY) bochs.log

.PHONY: all run clean

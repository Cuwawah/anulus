# Anulus

A hobby operating system kernel written from scratch for i386. Boots from a 1.44 MB floppy image via a custom two-stage bootloader, enters 32-bit protected mode with paging, and runs a preemptive multitasking kernel with ring-3 user-mode processes.

## Features

- **Custom bootloader** — two-stage, loads kernel from floppy via BIOS INT 0x13 with DMA-aware chunked reads, retries, and controller reset
- **Physical memory manager** — bitmap-based PMM placed just after the kernel image (page-aligned, follows `_kernel_end`)
- **Virtual memory** — two-level page tables, identity-mapped, per-process page directories with clone/free
- **Preemptive scheduling** — 100 Hz PIT timer, round-robin with 5-tick quantum, ring-3 processes preempted directly
- **Ring-3 user mode** — IRET-based transition to CPL 3, position-independent user programs
- **System calls** — INT 0x80 interface, 15 syscalls (exit, getpid, write, read, yield, sleep, get_ticks, ps, kill, putchar, getchar, malloc, free, get_page_size, sbrk)
- **Interactive shell** — VGA text mode, keyboard input, built-in commands
- **Process management** — create, kill, yield, process listing

## Boot chain

```
BIOS → bootsect.s (0x7C00) → loads 350 sectors to 0x10000
  → sets up multiboot info at 0x8000
  → enables A20, loads GDT, switches to protected mode
  → jumps to kernel.c:kmain()
  → init: IDT → PIC → PIT → PMM → VMM → GDT/TSS → processes
  → shell + demo tasks run cooperatively, user programs run preemptively
```

## Build

Requires: `clang` (i386-pc-none-elf target), `nasm`, `lld`, `llvm-objcopy`, Bochs

```bash
make        # build os.img
make run    # build + launch Bochs
make clean  # remove artifacts
```

### Windows setup (this machine)

Toolchain is a portable, user-scope install under `C:\Users\UWAWAH\anulus-tools`
(no admin rights needed):

| Tool | Location | Source |
|------|----------|--------|
| clang / ld.lld / llvm-objcopy | `anulus-tools\llvm\llvm-mingw-20260922-ucrt-x86_64\bin` | [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) |
| nasm 3.02, make 4.4.1 | `anulus-tools\bin` | nasm.us, ezwinports |
| Bochs 3.1 | `anulus-tools\bochs` | [Bochs releases](https://github.com/bochs-emu/Bochs/releases) |

`anulus-tools\bin` and the llvm-mingw `bin` are on the user PATH.
`make` uses Git Bash (`SHELL = C:/PROGRA~1/Git/bin/bash.exe`) for image assembly.
The Makefile hardcodes these paths at the top — override with e.g. `make CC=/path/to/clang`.

## Shell commands

| Command | Description |
|---------|-------------|
| `help` | List available commands |
| `clear` | Clear screen |
| `info` | Boot info (bootloader, OS, memory) |
| `meminfo` | Physical memory usage |
| `paging` | Paging status |
| `ps` | List running processes |
| `kill <pid>` | Kill a process |
| `syscall-test` | Test INT 0x80 syscall interface |
| `user-test` | Run a ring 3 user-mode program |
| `user-counter` | Ring3 counter demo (5 ticks) |
| `user-echo` | Ring3 echo demo |
| `user-hang` | Ring3 infinite loop (preemption test) |
| `echo <text>` | Print text |
| `colors` | Show VGA color palette |
| `ticks` | Show PIT timer tick count |
| `div0` | Trigger divide-by-zero exception |
| `reboot` | Reboot the machine |

## System calls

| # | Name | Description |
|---|------|-------------|
| 0 | EXIT | Terminate current process |
| 1 | GETPID | Return current PID |
| 2 | WRITE | Write buffer to fd (1 = VGA) |
| 3 | READ | Read from fd (0 = keyboard) |
| 4 | YIELD | Yield to next process |
| 5 | SLEEP | Sleep for N ticks |
| 6 | GET_TICKS | Return uptime in ticks |
| 7 | PS | Return process list |
| 8 | KILL | Kill process by PID |
| 9 | PUTCHAR | Write single character to VGA |
| 10 | GETCHAR | Read single character from keyboard |
| 11 | MALLOC | Allocate user memory page |
| 12 | FREE | Free user memory page |
| 13 | GET_PAGE_SIZE | Returns 4096 |
| 14 | SBRK | Grow/shrink heap (maps pages on demand) |

## Bugs fixed

- **Dual VGA cursor** — syscall.c had duplicate vga_row/vga_col causing cursor desync
- **TSS busy flag** — GDT TSS access byte was 0xE9 (busy), fixed to 0x89 (available)
- **Cloned PD leak** — process exit/kill now frees cloned page directories
- **vmm_map_page PD parameter** — added explicit PD parameter to avoid always using kernel_pd
- **Bootloader DMA clamp** — drive/head registers clobbered by 64K boundary fix; preserved via push/pop
- **Bootloader retry loop** — disk reads now retry up to 3 times with controller reset

## Known limitations

- Identity-mapped only (physical = virtual), no demand paging
- No filesystem — programs are embedded as raw binary blobs in the kernel image
- No dynamic linking — user programs are position-independent assembly
- Single-CPU only
- No user-mode memory protection beyond page tables

## License

MIT

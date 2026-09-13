; Multiboot1 header — compatible with Bochs -kernel
MB1_MAGIC    equ 0x1BADB002
MB1_FLAGS    equ 0x00000003      ; page align + memory info
MB1_CHECKSUM equ -(MB1_MAGIC + MB1_FLAGS)

section .multiboot
    dd MB1_MAGIC
    dd MB1_FLAGS
    dd MB1_CHECKSUM

section .bss
align 16
stack_bottom:
    resb 16384                  ; 16 KB stack
stack_top:

section .text
global _start
extern kmain

_start:
    mov esp, stack_top
    push 0                      ; clear EFLAGS
    popfd
    push eax                    ; multiboot magic
    push ebx                    ; multiboot info pointer
    call kmain

.hang:
    cli
    hlt
    jmp .hang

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
extern _bss_start
extern _bss_end

_start:
    mov esp, stack_top

    ; Preserve the multiboot arguments across the wipe below
    ; (rep stosb clobbers EAX/ECX/EDI; EBX is preserved).
    mov edx, eax                    ; multiboot magic

    ; Zero .bss: not file-backed, so it is still RAM garbage here.
    mov edi, _bss_start
    mov ecx, _bss_end
    sub ecx, edi
    xor eax, eax
    cld
    rep stosb

    push 0                      ; clear EFLAGS
    popfd
    ; cdecl args are pushed right-to-left: arg1 first, arg0 last.
    push ebx                    ; mb_info   (kmain arg1)
    push edx                    ; mb_magic  (kmain arg0)
    call kmain

.hang:
    cli
    hlt
    jmp .hang

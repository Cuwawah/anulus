; context_switch.s — low-level register save/restore for task switching
;
; u32 context_switch(u32 new_esp, u32 new_cr3);
;
; Saves callee-saved registers onto current stack.
; Switches CR3 (page tables) and to new stack.
; Restores registers, returns.
; Return value = old ESP (for saving into TCB).
;
; Also updates TSS esp0 so that the next ring 3→ring 0 transition
; (interrupt/syscall) uses the new process's kernel stack.

section .text
global context_switch
extern gdt_tss_ptr

context_switch:
    ; Stack on entry: [ret_addr] [new_esp] [new_cr3]
    ;   [esp+0]  = ret_addr
    ;   [esp+4]  = new_esp
    ;   [esp+8]  = new_cr3
    push ebp
    push ebx
    push esi
    push edi
    ; After 4 pushes (16 bytes):
    ;   [esp+0]  = saved_edi
    ;   [esp+4]  = saved_esi
    ;   [esp+8]  = saved_ebx
    ;   [esp+12] = saved_ebp
    ;   [esp+16] = ret_addr
    ;   [esp+20] = new_esp
    ;   [esp+24] = new_cr3

    ; EAX = current ESP (saved regs on old stack = old_esp)
    mov eax, esp

    ; ── Update TSS esp0 for next ring 3→ring 0 transition ──────
    ; tss.esp0 = top of new process's kernel stack
    ; (new_esp is on the new kernel stack; page-align down + PAGE_SIZE)
    mov ecx, [gdt_tss_ptr]     ; ecx = &tss
    mov edx, [esp + 20]        ; edx = new_esp
    and edx, 0xFFFFF000        ; page-align down
    add edx, 4096              ; top of page = kernel stack top
    mov [ecx + 4], edx         ; tss.esp0 = kernel stack top

    ; ── Switch page tables ──────────────────────────────────────
    mov ecx, [esp + 24]
    mov cr3, ecx

    ; ── Load new stack ──────────────────────────────────────────
    mov esp, [esp + 20]

    ; Restore callee-saved regs from new stack
    pop edi
    pop esi
    pop ebx
    pop ebp

    ; Return (pops EIP from new stack → jumps to restored context)
    ret

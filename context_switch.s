; context_switch.s — low-level register save/restore for task switching
;
; void context_switch(u32 new_esp, u32 new_cr3, u32 *old_esp_out);
;
; Saves callee-saved registers onto current stack.
; Switches CR3 (page tables) and to new stack.
; Restores registers, returns.
;
; The yielder's saved ESP is written through old_esp_out *before* the
; stacks are swapped. It cannot be collected by the caller afterwards:
; the new context may be a process that has never run (its frame is the
; one built by process_create), in which case execution never returns
; to the yielder's process_yield() frame and the bookkeeping would be
; lost forever — leaving the TCB with a stale stack_ptr.
;
; Also updates TSS esp0 so that the next ring 3→ring 0 transition
; (interrupt/syscall) uses the new process's kernel stack.

section .text
global context_switch
extern gdt_tss_ptr

context_switch:
    ; Stack on entry: [ret_addr] [new_esp] [new_cr3] [old_esp_out]
    ;   [esp+0]  = ret_addr
    ;   [esp+4]  = new_esp
    ;   [esp+8]  = new_cr3
    ;   [esp+12] = old_esp_out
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
    ;   [esp+28] = old_esp_out

    ; EAX = current ESP (saved regs on old stack = old_esp)
    mov eax, esp

    ; Publish the yielder's saved stack pointer while we are still on
    ; the yielder's stack and address space.
    mov edx, [esp + 28]
    mov [edx], eax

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

; process_entry.s — first-time entry for new processes
;
; void process_entry(u32 *stack, void (*entry)(void));
;
; Called once by process_start(). Loads the new process's kernel stack,
; restores saved registers, and jumps to the process entry function.
; Never returns to caller.

section .text
global process_entry

process_entry:
    ; Stack on entry: [ret_addr] [stack] [entry]
    mov ebx, [esp + 8]     ; save entry pointer BEFORE switching stack
    mov esp, [esp + 4]     ; switch to new process's kernel stack
    ; Stack now: [EBX=0] [ESI=0] [EDI=0] [EBP=0] [entry_point]
    pop ebp                ; = 0
    pop edi                ; = 0
    pop esi                ; = 0
    pop ebx                ; = 0 (overwrites our saved entry, that's ok)
    ; Stack: [entry_point]
    ret                    ; pops entry_point → jumps to process code

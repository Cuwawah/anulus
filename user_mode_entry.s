; user_mode_entry.s — ring 0→3 transition + embedded user program
;
; user_mode_entry: runs at ring 0, does IRET to enter ring 3
; user_code:       copied into user pages at process creation time

section .text
global user_mode_entry
global user_code
global user_code_size

; ── Ring 0 → Ring 3 transition ────────────────────────────────
; Called from process_entry's ret. Stack contains IRET frame:
;   [esp+0]  = EIP  (user code address)
;   [esp+4]  = CS   (0x1B, ring 3 code, RPL=3)
;   [esp+8]  = EFLAGS (IF=1)
;   [esp+12] = ESP  (top of user stack)
;   [esp+16] = SS   (0x23, ring 3 data, RPL=3)
user_mode_entry:
    iret

; ── Embedded ring 3 test program ──────────────────────────────
; This code is COPIED into user pages at process creation.
; It runs at CPL=3. Uses INT 0x80 for syscalls.
;
; Position-independent: uses CALL/POP to get runtime EIP,
; then LEA to reference the message at a known offset.
user_code:
    ; get_eip: push address of next instruction, pop into esi
    call .geteip                ; E8 00 00 00 00 (5 bytes)
.geteip:
    pop esi                     ; 5E (1 byte) — ESI = addr of .geteip

    ; write(1, msg, 20)
    mov eax, 4                  ; B8 04 00 00 00 (5 bytes)
    mov ebx, 1                  ; BB 01 00 00 00 (5 bytes)
    lea ecx, [esi + 32]         ; 8D 4E 20 (3 bytes) — msg is 32 bytes after .geteip
    mov edx, 20                 ; BA 14 00 00 00 (5 bytes)
    int 0x80                    ; CD 80 (2 bytes)

    ; exit(0)
    mov eax, 0                  ; B8 00 00 00 00 (5 bytes)
    xor ebx, ebx                ; 31 DB (2 bytes)
    int 0x80                    ; CD 80 (2 bytes)

.hang:
    jmp .hang                   ; EB FE (2 bytes)

; Message lives right after the code
msg:
    db "  Hello from ring 3!", 10

; Total user_code size (calculated by assembler via $-user_code)
user_code_size equ $ - user_code

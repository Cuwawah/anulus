; prog_counter.s — ring 3 counter demo (position-independent)
section .text
global prog_counter
global prog_counter_size

prog_counter:
    call .geteip
.geteip:
    pop esi                     ; ESI = addr of .geteip
    mov edi, 5                  ; loop 5 times
.loop:
    push esi
    push edi
    mov eax, 4                  ; SYS_WRITE
    mov ebx, 1
    lea ecx, [esi + 63]         ; msg is 63 bytes after .geteip (msg@0x44, geteip@0x05)
    mov edx, 5                  ; "tick\n" = 5 bytes
    int 0x80
    mov eax, 5                  ; SYS_SLEEP
    mov ebx, 500
    int 0x80
    mov eax, 4                  ; SYS_YIELD
    int 0x80
    pop edi
    pop esi
    dec edi
    jnz .loop
    mov eax, 0                  ; SYS_EXIT
    xor ebx, ebx
    int 0x80
.hang:
    jmp .hang
msg:
    db "tick", 10
; msg at offset: call(5)+pop(1)+mov*? keep LEA as esi+34, pad to match
    db 0, 0
prog_counter_size equ $ - prog_counter

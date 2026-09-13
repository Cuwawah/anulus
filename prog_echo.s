; prog_echo.s — ring 3 echo demo: read a line, write it back, exit
section .text
global prog_echo
global prog_echo_size

prog_echo:
    call .geteip
.geteip:
    pop esi                     ; ESI = .geteip
    ; read(0, buf, 64) — buf is right after code at esi+40
    mov eax, 3                  ; SYS_READ
    xor ebx, ebx
    lea ecx, [esi + 52]         ; buf is 52 bytes after .geteip (buf@0x39, geteip@0x05)
    mov edx, 64
    int 0x80
    ; eax = nread, write(1, buf, nread)
    mov edx, eax
    mov eax, 2                  ; SYS_WRITE
    mov ebx, 1
    lea ecx, [esi + 52]
    int 0x80
    mov eax, 0                  ; SYS_EXIT
    xor ebx, ebx
    int 0x80
.hang:
    jmp .hang
    ; pad so buf lands at esi+40
    db 0, 0, 0, 0, 0, 0
buf:
    times 64 db 0
prog_echo_size equ $ - prog_echo

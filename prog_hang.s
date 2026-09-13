; prog_hang.s — ring 3 preemption test: infinite loop, zero syscalls.
; If preemption works, the shell stays responsive while this runs.
section .text
global prog_hang
global prog_hang_size

prog_hang:
    jmp prog_hang               ; EB FE (2 bytes)

prog_hang_size equ $ - prog_hang

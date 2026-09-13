; isr_stub.s — 256 ISR stubs for the IDT
; Each stub pushes error code (or dummy 0) + interrupt number, saves state, calls C handler

bits 32

extern isr_handler

; Macro: interrupts WITHOUT CPU-pushed error code
%macro ISR_NOERRCODE 1
global isr%1
isr%1:
    push dword 0        ; dummy error code
    push dword %1       ; interrupt number
    jmp isr_common_stub
%endmacro

; Macro: interrupts WITH CPU-pushed error code
%macro ISR_ERRCODE 1
global isr%1
isr%1:
    push dword %1       ; interrupt number (error code already on stack)
    jmp isr_common_stub
%endmacro

; ── Common ISR stub: saves state, calls C handler, restores state ──
isr_common_stub:
    pusha               ; push EDI, ESI, EBP, ESP, EBX, EDX, ECX, EAX

    push ds
    push es
    push fs
    push gs

    mov ax, 0x10        ; kernel data segment selector
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push esp            ; pass pointer to registers_t as argument
    call isr_handler
    add esp, 4          ; clean up argument

    pop gs
    pop fs
    pop es
    pop ds

    popa

    add esp, 8          ; remove interrupt number + error code
    iret

; ══════════════════════════════════════════════════════════════
; CPU Exceptions (INT 0-31)
; ══════════════════════════════════════════════════════════════

ISR_NOERRCODE 0         ; Divide By Zero
ISR_NOERRCODE 1         ; Debug
ISR_NOERRCODE 2         ; Non Maskable Interrupt
ISR_NOERRCODE 3         ; Breakpoint
ISR_NOERRCODE 4         ; Overflow
ISR_NOERRCODE 5         ; Bound Range Exceeded
ISR_NOERRCODE 6         ; Invalid Opcode
ISR_NOERRCODE 7         ; Device Not Available
ISR_ERRCODE   8         ; Double Fault
ISR_NOERRCODE 9         ; Coprocessor Segment Overrun
ISR_ERRCODE   10        ; Invalid TSS
ISR_ERRCODE   11        ; Segment Not Present
ISR_ERRCODE   12        ; Stack-Segment Fault
ISR_ERRCODE   13        ; General Protection Fault
ISR_ERRCODE   14        ; Page Fault
ISR_NOERRCODE 15        ; Reserved
ISR_NOERRCODE 16        ; x87 FPU Error
ISR_ERRCODE   17        ; Alignment Check
ISR_NOERRCODE 18        ; Machine Check
ISR_NOERRCODE 19        ; Reserved
ISR_NOERRCODE 20        ; Reserved
ISR_NOERRCODE 21        ; Reserved
ISR_NOERRCODE 22        ; Reserved
ISR_NOERRCODE 23        ; Reserved
ISR_NOERRCODE 24        ; Reserved
ISR_NOERRCODE 25        ; Reserved
ISR_NOERRCODE 26        ; Reserved
ISR_NOERRCODE 27        ; Reserved
ISR_NOERRCODE 28        ; Reserved
ISR_NOERRCODE 29        ; Reserved
ISR_NOERRCODE 30        ; Reserved
ISR_NOERRCODE 31        ; Reserved

; ══════════════════════════════════════════════════════════════
; Hardware IRQs (INT 32-47) — mapped from PIC
; ══════════════════════════════════════════════════════════════

ISR_NOERRCODE 32        ; IRQ 0  — PIT Timer
ISR_NOERRCODE 33        ; IRQ 1  — Keyboard
ISR_NOERRCODE 34        ; IRQ 2  — Cascade (slave PIC)
ISR_NOERRCODE 35        ; IRQ 3  — COM2
ISR_NOERRCODE 36        ; IRQ 4  — COM1
ISR_NOERRCODE 37        ; IRQ 5  — LPT2 / Sound
ISR_NOERRCODE 38        ; IRQ 6  — Floppy
ISR_NOERRCODE 39        ; IRQ 7  — LPT1 / Spurious
ISR_NOERRCODE 40        ; IRQ 8  — RTC
ISR_NOERRCODE 41        ; IRQ 9  — ACPI / PCI
ISR_NOERRCODE 42        ; IRQ 10 — PCI
ISR_NOERRCODE 43        ; IRQ 11 — PCI
ISR_NOERRCODE 44        ; IRQ 12 — PS/2 Mouse
ISR_NOERRCODE 45        ; IRQ 13 — FPU / Coprocessor
ISR_NOERRCODE 46        ; IRQ 14 — Primary ATA
ISR_NOERRCODE 47        ; IRQ 15 — Secondary ATA

; ══════════════════════════════════════════════════════════════
; System Call (INT 0x80)
; ══════════════════════════════════════════════════════════════

ISR_NOERRCODE 128       ; System Call (int 0x80)

; ══════════════════════════════════════════════════════════════
; Reserved interrupts (INT 48-255)
; ══════════════════════════════════════════════════════════════

%assign i 48
%rep 208
    %if i != 128
        ISR_NOERRCODE i
    %endif
%assign i i+1
%endrep

; bootsect.s — Stage 1 bootloader: loads kernel from floppy, switches to protected mode, boots it
; Loaded by BIOS at 0x7C00 (512 bytes)
; Kernel is located on floppy starting at sector 1, loaded to 0x10000
;
; 1.44MB floppy geometry: 80 cylinders, 2 heads, 18 sectors/track
; BIOS INT 0x13 cannot cross track boundaries in a single call.

KERNEL_SEG    equ 0x1000        ; real mode segment (0x1000:0x0000 = 0x10000)
KERNEL_OFFSET equ 0x0000
SECTORS_TO_LOAD equ 350         ; load 350 sectors (175 KB, enough for kernel + embedded progs)
SECTORS_PER_TRACK equ 18
MB1_MAGIC     equ 0x2BADB002    ; multiboot1 magic (in EAX)
FLOPPY_DRIVE  equ 0x00

section .text
bits 16
org 0x7C00
global _start

_start:
    ; Set up segments and stack
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00       ; stack grows down from below bootloader
    cld

    ; Save boot drive number (BIOS passes it in DL)
    mov [boot_drive], dl

    ; Print loading message
    mov si, msg_loading
    call print_string

    ; ── Reset floppy controller ────────────────────────────────
    xor ax, ax                      ; AH=00h: reset disk
    mov dl, [boot_drive]
    int 0x13
    jc .disk_error

    ; ── Multi-track floppy read ────────────────────────────────
    ; LBA-based approach: convert LBA to CHS before each BIOS call.
    ; BIOS INT 0x13 cannot cross track boundaries in a single call.

    mov ax, KERNEL_SEG
    mov es, ax
    mov bx, KERNEL_OFFSET   ; ES:BX = 0x1000:0x0000 = 0x10000

    mov word [sectors_remaining], SECTORS_TO_LOAD

.read_loop:
    cmp word [sectors_remaining], 0
    jz .read_done

    ; ── Convert LBA to CHS ──
    ; sector = (LBA % 18) + 1
    ; head   = (LBA / 18) % 2
    ; cyl    = LBA / 36
    mov ax, [lba_current]
    xor dx, dx
    mov cx, SECTORS_PER_TRACK       ; 18
    div cx                           ; AX = LBA/18, DX = LBA%18
    inc dl                           ; DL = sector (1-indexed)

    ; Save sector (DL) before second division clobbers DX
    push dx

    xor dx, dx
    mov cx, 2
    div cx                           ; AX = cylinder, DX = head

    ; Restore sector into CL, build CH/S/DH/DL for INT 0x13
    pop cx                           ; CL = sector, CH = 0
    mov ch, al                       ; CH = cylinder (low 8 bits)
    mov dh, dl                       ; DH = head
    mov dl, [boot_drive]             ; DL = drive

    ; ── Sectors to read on this track (don't cross boundary) ──
    xor ah, ah
    mov al, SECTORS_PER_TRACK        ; 18
    sub al, cl                       ; AL = 18 - sector
    inc al                           ; AL = sectors left on track

    ; Clamp to remaining
    cmp ax, [sectors_remaining]
    jbe .count_ok
    mov ax, [sectors_remaining]
.count_ok:

    ; ── Clamp to DMA boundary (don't cross 64KB physical) ──
    push ax                             ; save proposed count
    shl ax, 9                           ; AX = count * 512 (bytes)
    add ax, bx                          ; would this cross 0x10000?
    pop ax                              ; restore count
    jnc .no_dma_fix                     ; no carry = safe

    ; Would cross 64KB boundary — limit to what fits.
    ; NOTE: DX holds head (DH) / drive (DL) for INT 0x13 — preserve it!
    push dx                           ; save head/drive
    mov dx, bx
    neg dx                              ; DX = 65536 - BX (bytes until boundary)
    shr dx, 9                           ; DX = sectors that fit
    mov ax, dx                          ; use reduced count
    pop dx                              ; restore head/drive
.no_dma_fix:

    ; ── BIOS INT 0x13 AH=02h: read sectors (up to 3 attempts) ──
    ; AL=count, CH=cyl, CL=sector, DH=head, DL=drive, ES:BX=buffer.
    ; Failed attempts may clobber AX/CX/DX, so stash params on stack.
    mov byte [read_tries], 3
    push ax                ; save count
    push cx                ; save cyl/sector
    push dx                ; save head/drive
.retry_read:
    pop dx                 ; restore head/drive
    pop cx                 ; restore cyl/sector
    pop ax                 ; restore count
    push ax
    push cx
    push dx
    mov ah, 0x02                        ; function: read sectors
    push bx                             ; save buffer (INT 0x13 may clobber BX)
    int 0x13
    jnc .read_ok
    ; Failed — balance stack, reset controller, retry same chunk
    pop bx                              ; restore buffer offset
    xor ah, ah                          ; AH=00h: reset disk
    mov dl, [boot_drive]
    int 0x13
    dec byte [read_tries]
    jnz .retry_read
    add sp, 6                           ; discard saved ax/cx/dx
    jmp .disk_error                     ; out of retries

.read_ok:
    ; AX = BIOS return (AL = sectors actually transferred)
    pop bx                           ; restore buffer offset (stack: saved dx/cx/ax below)
    add sp, 6                        ; discard saved ax/cx/dx
    xor ah, ah                       ; AX = sectors actually read

    ; ── Update LBA and remaining count ──
    add [lba_current], ax
    sub [sectors_remaining], ax

    ; ── Advance buffer: BX += AX * 512 ──
    shl ax, 9
    add bx, ax
    jnc .no_segment_wrap
    mov ax, es
    add ax, 0x1000
    mov es, ax
.no_segment_wrap:

    jmp .read_loop

.read_done:

    ; Print success
    mov si, msg_ok
    call print_string

    ; Set up multiboot info struct at 0x8000
    mov ax, 0x0000
    mov es, ax
    mov di, 0x8000
    mov ecx, 64
    xor eax, eax
    rep stosd               ; zero out 256 bytes

    ; Fill multiboot info
    mov word [0x8000 + 0], 0x0007  ; flags: bit 0 (mem info), bit 1 (boot device), bit 2 (cmd line)
    mov dword [0x8000 + 4], 640     ; mem_lower (640 KiB conventional)
    mov dword [0x8000 + 8], 124928  ; mem_upper (128MB - 1MB = 127MB in KiB = ~127*1024)
    ; boot device at offset 12: 0x00000000 (floppy A, partition 0)
    mov dword [0x8000 + 12], 0
    ; bootloader_name at offset 284
    mov dword [0x8000 + 284], boot_name
    ; terminator at offset 0
    mov dword [0x8000 + 0], 0x0007  ; re-write flags

    ; Enable A20 line
    call enable_a20

    ; Load GDT
    lgdt [gdt_descriptor]

    ; Switch to protected mode
    mov eax, cr0
    or eax, 1              ; set PE (Protection Enable) bit
    mov cr0, eax

    ; Far jump to flush CPU pipeline and load CS with code selector
    jmp 0x08:protected_mode_entry

; --- Disk error handler ---
.disk_error:
    mov si, msg_disk_err
    call print_string
    ; Print BIOS error code (AH) as hex
    mov al, ah
    call print_hex_byte
    mov si, msg_crlf
    call print_string
.halt:
    cli
    hlt
    jmp .halt

; --- Print hex byte (AL) ---
print_hex_byte:
    push ax
    shr al, 4
    call print_hex_nib
    pop ax
    and al, 0x0F
    call print_hex_nib
    ret

print_hex_nib:
    cmp al, 10
    jb .digit
    add al, 'A' - 10
    jmp .print
.digit:
    add al, '0'
.print:
    mov ah, 0x0E
    mov bh, 0
    int 0x10
    ret

; --- Print string (DS:SI) ---
print_string:
    lodsb
    or al, al
    jz .done
    mov ah, 0x0E
    mov bh, 0
    int 0x10
    jmp print_string
.done:
    ret

; --- Enable A20 line (fast A20 via port 0x92) ---
enable_a20:
    in al, 0x92
    or al, 2
    out 0x92, al
    ret

; --- Data ---
boot_drive: db 0
lba_current: dw 1               ; current LBA to read (start at 1 = sector after boot)
sectors_remaining: dw 0         ; sectors left to read
read_tries: db 0                ; remaining attempts for current chunk
msg_loading: db "Loading kernel...", 13, 10, 0
msg_ok:      db "OK", 13, 10, 0
msg_disk_err: db "Disk error! code=0x", 0
msg_crlf:    db 13, 10, 0
boot_name:   db "Anulus", 0

; --- GDT ---
gdt_start:
    ; Null descriptor
    dq 0
    ; Code segment (selector 0x08): base=0, limit=4GB, execute/read
    dw 0xFFFF    ; limit low
    dw 0x0000    ; base low
    db 0x00      ; base mid
    db 10011010b ; access: present, ring 0, code, readable
    db 11001111b ; flags: 4KB granularity, 32-bit + limit high
    db 0x00      ; base high
    ; Data segment (selector 0x10): base=0, limit=4GB, read/write
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 10010010b ; access: present, ring 0, data, writable
    db 11001111b
    db 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1   ; size
    dd gdt_start                  ; offset

; --- 32-bit protected mode ---
bits 32
protected_mode_entry:
    ; Set up data segments
    mov ax, 0x10      ; data segment selector
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Set up stack in protected mode
    mov esp, 0x90000

    ; Prepare multiboot arguments
    mov eax, MB1_MAGIC
    mov ebx, 0x8000   ; multiboot info struct at 0x8000

    ; Jump to kernel at KERNEL_SEG:KERNEL_OFFSET
    ; In protected mode, linear address = segment*16 + offset
    ; But we're using flat segments (base=0), so just jump to 0x10000
    jmp KERNEL_SEG * 16 + KERNEL_OFFSET

; --- Boot sector padding and signature ---
times 510 - ($ - $$) db 0
dw 0xAA55

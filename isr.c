#include "idt.h"
#include "vmm.h"

extern void irq_handler(registers_t *regs);
extern void syscall_handler(registers_t *regs);

static const char *exception_names[] = {
    "Divide By Zero",           "Debug",
    "Non Maskable Interrupt",   "Breakpoint",
    "Overflow",                 "Bound Range Exceeded",
    "Invalid Opcode",           "Device Not Available",
    "Double Fault",             "Coprocessor Segment Overrun",
    "Invalid TSS",              "Segment Not Present",
    "Stack-Segment Fault",      "General Protection Fault",
    "Page Fault",               "Reserved",
    "x87 FPU Error",            "Alignment Check",
    "Machine Check",            "Reserved",
    "Reserved",                 "Reserved",
    "Reserved",                 "Reserved",
    "Reserved",                 "Reserved",
    "Reserved",                 "Reserved",
    "Reserved",                 "Reserved",
    "Reserved",                 "Reserved"
};

static void print_hex(u32 val) {
    char buf[11] = "0x00000000";
    static const char hex[] = "0123456789abcdef";
    for (int i = 9; i >= 2; i--) {
        buf[i] = hex[val & 0xF];
        val >>= 4;
    }
    char *s = buf;
    while (*s) {
        asm volatile("outb %0, $0xe9" : : "a"(*s)); /* debug port */
        s++;
    }
    /* Print via VGA directly */
    volatile u16 *vga = (volatile u16 *)0xB8000;
    static int pos = 0;
    s = buf;
    while (*s) {
        vga[pos++] = (u16)(*s) | (0x0F << 8);
        s++;
    }
    vga[pos++] = (u16)' ' | (0x0F << 8);
}

static void vga_print(const char *s) {
    volatile u16 *vga = (volatile u16 *)0xB8000;
    static int pos = 0;
    /* Find current cursor position by scanning for cursor marker */
    pos = 0;
    while (vga[pos] != 0) pos++;
    pos = 0; /* reset to top-left for exception display */

    /* Clear screen first (white on black) */
    for (int i = 0; i < 80 * 25; i++)
        vga[i] = (u16)(' ') | (0x00 << 8);

    pos = 0;
    while (*s) {
        if (*s == '\n') {
            pos = ((pos / 80) + 1) * 80;
        } else {
            vga[pos++] = (u16)(*s) | (0x4F << 8); /* white on red */
        }
        s++;
    }
}

static void vga_print_at(const char *s, int row, u8 attr) {
    volatile u16 *vga = (volatile u16 *)0xB8000;
    int pos = row * 80;
    while (*s) {
        if (*s == '\n') {
            pos = ((pos / 80) + 1) * 80;
        } else {
            vga[pos++] = (u16)(*s) | ((u32)attr << 8);
        }
        s++;
    }
}

static void print_hex_at(u32 val, int row, int col, u8 attr) {
    volatile u16 *vga = (volatile u16 *)0xB8000;
    char buf[11] = "0x00000000";
    static const char hex[] = "0123456789abcdef";
    for (int i = 9; i >= 2; i--) {
        buf[i] = hex[val & 0xF];
        val >>= 4;
    }
    int pos = row * 80 + col;
    char *s = buf;
    while (*s) {
        vga[pos++] = (u16)(*s) | ((u32)attr << 8);
        s++;
    }
}

void isr_handler(registers_t *regs) {
    u32 int_num = regs->int_number;

    /* System call (INT 0x80) */
    if (int_num == 128) {
        syscall_handler(regs);
        return;
    }

    /* Hardware IRQs (INT 32-47) — dispatch to IRQ handler */
    if (int_num >= 32 && int_num < 48) {
        irq_handler(regs);
        return;
    }

    /* Page Fault (INT 14) — enhanced diagnostic display */
    if (int_num == 14) {
        u32 fault_addr = read_cr2();
        u32 err = regs->error_code;

        volatile u16 *vga = (volatile u16 *)0xB8000;
        for (int i = 0; i < 80 * 25; i++)
            vga[i] = (u16)(' ') | (0x00 << 8);

        vga_print_at("!! PAGE FAULT !!", 0, 0x4F);

        vga_print_at("Faulting address:", 2, 0x0F);
        print_hex_at(fault_addr, 3, 0, 0x0A);

        vga_print_at("Error code:", 4, 0x0F);
        print_hex_at(err, 5, 0, 0x0A);

        vga_print_at("Cause:", 6, 0x0F);
        if (!(err & 1))
            vga_print_at("  Non-present page", 7, 0x0E);
        else
            vga_print_at("  Protection violation", 7, 0x0E);

        vga_print_at("Access:", 8, 0x0F);
        if (err & 2)
            vga_print_at("  Write", 9, 0x0E);
        else
            vga_print_at("  Read", 9, 0x0E);

        vga_print_at("Mode:", 10, 0x0F);
        if (err & 4)
            vga_print_at("  User", 11, 0x0E);
        else
            vga_print_at("  Supervisor", 11, 0x0E);

        vga_print_at("EIP:", 13, 0x0F);
        print_hex_at(regs->eip, 14, 0, 0x0B);
        vga_print_at("ESP:", 15, 0x0F);
        print_hex_at(regs->esp, 16, 0, 0x0B);

        vga_print_at("System Halted.", 18, 0xCF);
        for (;;)
            asm volatile("cli; hlt");
    }

    /* CPU exception (INT 0-31, except 14) — display error and halt */
    /* Clear screen (white on black) */
    volatile u16 *vga = (volatile u16 *)0xB8000;
    for (int i = 0; i < 80 * 25; i++)
        vga[i] = (u16)(' ') | (0x00 << 8);

    vga_print_at("!! KERNEL EXCEPTION !!", 0, 0x4F);

    const char *name = (int_num < 32) ? exception_names[int_num] : "Unknown Exception";
    vga_print_at(name, 2, 0xCF);

    vga_print_at("Interrupt:", 4, 0x0F);
    print_hex_at(int_num, 4, 12, 0x0A);

    vga_print_at("Error Code:", 5, 0x0F);
    print_hex_at(regs->error_code, 5, 13, 0x0A);

    vga_print_at("EIP:", 7, 0x0F);
    print_hex_at(regs->eip, 7, 5, 0x0B);

    vga_print_at("CS:", 8, 0x0F);
    print_hex_at(regs->cs, 8, 4, 0x0B);

    vga_print_at("EFLAGS:", 9, 0x0F);
    print_hex_at(regs->eflags, 9, 9, 0x0B);

    vga_print_at("ESP:", 10, 0x0F);
    print_hex_at(regs->esp, 10, 5, 0x0B);

    vga_print_at("EAX:", 12, 0x0F);
    print_hex_at(regs->eax, 12, 5, 0x07);
    vga_print_at("EBX:", 13, 0x0F);
    print_hex_at(regs->ebx, 13, 5, 0x07);
    vga_print_at("ECX:", 14, 0x0F);
    print_hex_at(regs->ecx, 14, 5, 0x07);
    vga_print_at("EDX:", 15, 0x0F);
    print_hex_at(regs->edx, 15, 5, 0x07);

    vga_print_at("System Halted.", 17, 0xCF);

    /* Halt forever */
    for (;;)
        asm volatile("cli; hlt");
}

#include "idt.h"
#include "irq.h"

static inline void outb(u16 port, u8 val) {
    asm volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline u8 inb(u16 port) {
    u8 ret;
    asm volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* IRQ handler table — one function pointer per IRQ (16 total) */
static irq_handler_t irq_handlers[16] = {0};

/* Send End-Of-Interrupt to PIC */
static void pic_eoi(u8 irq) {
    if (irq >= 8)
        outb(0xA0, 0x20);  /* EOI to slave PIC */
    outb(0x20, 0x20);      /* EOI to master PIC */
}

/* Remap the 8259 PIC: IRQ 0-7 → INT 32-39, IRQ 8-15 → INT 40-47 */
void irq_init(void) {
    /* Save current masks */
    u8 master_mask = inb(0x21);
    u8 slave_mask  = inb(0xA1);

    /* ICW1: begin initialization, expect ICW4 */
    outb(0x20, 0x11);
    outb(0xA0, 0x11);

    /* ICW2: vector offset */
    outb(0x21, 0x20);   /* master: IRQ 0-7 → INT 32-39 */
    outb(0xA1, 0x28);   /* slave:  IRQ 8-15 → INT 40-47 */

    /* ICW3: wiring */
    outb(0x21, 0x04);   /* master: slave on IRQ 2 */
    outb(0xA1, 0x02);   /* slave:  cascade identity */

    /* ICW4: 8086 mode */
    outb(0x21, 0x01);
    outb(0xA1, 0x01);

    /* Restore saved masks */
    outb(0x21, master_mask);
    outb(0xA1, slave_mask);
}

void irq_register(u8 irq, irq_handler_t handler) {
    if (irq < 16)
        irq_handlers[irq] = handler;
}

/* Enable a specific IRQ line */
void irq_enable(u8 irq) {
    u16 port = (irq < 8) ? 0x21 : 0xA1;
    u8 mask = inb(port);
    mask &= ~(1 << (irq < 8 ? irq : irq - 8));
    outb(port, mask);
}

/* Disable a specific IRQ line */
void irq_disable(u8 irq) {
    u16 port = (irq < 8) ? 0x21 : 0xA1;
    u8 mask = inb(port);
    mask |= (1 << (irq < 8 ? irq : irq - 8));
    outb(port, mask);
}

/* Called from isr_handler for INT 32-47 */
void irq_handler(registers_t *regs) {
    u8 irq = regs->int_number - 32;

    /* Call registered handler if one exists */
    if (irq < 16 && irq_handlers[irq])
        irq_handlers[irq](regs);

    /* Send EOI */
    pic_eoi(irq);
}

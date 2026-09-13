#include "idt.h"

extern void isr0(void);
extern void isr1(void);
extern void isr2(void);
extern void isr3(void);
extern void isr4(void);
extern void isr5(void);
extern void isr6(void);
extern void isr7(void);
extern void isr8(void);
extern void isr9(void);
extern void isr10(void);
extern void isr11(void);
extern void isr12(void);
extern void isr13(void);
extern void isr14(void);
extern void isr15(void);
extern void isr16(void);
extern void isr17(void);
extern void isr18(void);
extern void isr19(void);
extern void isr20(void);
extern void isr21(void);
extern void isr22(void);
extern void isr23(void);
extern void isr24(void);
extern void isr25(void);
extern void isr26(void);
extern void isr27(void);
extern void isr28(void);
extern void isr29(void);
extern void isr30(void);
extern void isr31(void);
extern void isr32(void);
extern void isr33(void);
extern void isr34(void);
extern void isr35(void);
extern void isr36(void);
extern void isr37(void);
extern void isr38(void);
extern void isr39(void);
extern void isr40(void);
extern void isr41(void);
extern void isr42(void);
extern void isr43(void);
extern void isr44(void);
extern void isr45(void);
extern void isr46(void);
extern void isr47(void);

extern void isr128(void);

static idt_entry_t idt[256];
static idtr_t idtr;

void idt_set_gate(u8 num, u32 base, u16 sel, u8 flags) {
    idt[num].offset_low  = base & 0xFFFF;
    idt[num].offset_high = (base >> 16) & 0xFFFF;
    idt[num].selector    = sel;
    idt[num].zero        = 0;
    idt[num].type_attr   = flags;
}

static void idt_load(void) {
    asm volatile("lidt %0" : : "m"(idtr));
}

void idt_install(void) {
    idtr.limit = sizeof(idt) - 1;
    idtr.base  = (u32)&idt;

    for (int i = 0; i < 256; i++)
        idt_set_gate(i, 0, 0, 0);

    /* CPU exceptions (INT 0-31) — interrupt gate, ring 0 */
    u8 trap = 0x8E;
    idt_set_gate(0,  (u32)isr0,  0x08, trap);
    idt_set_gate(1,  (u32)isr1,  0x08, trap);
    idt_set_gate(2,  (u32)isr2,  0x08, trap);
    idt_set_gate(3,  (u32)isr3,  0x08, trap);
    idt_set_gate(4,  (u32)isr4,  0x08, trap);
    idt_set_gate(5,  (u32)isr5,  0x08, trap);
    idt_set_gate(6,  (u32)isr6,  0x08, trap);
    idt_set_gate(7,  (u32)isr7,  0x08, trap);
    idt_set_gate(8,  (u32)isr8,  0x08, trap);
    idt_set_gate(9,  (u32)isr9,  0x08, trap);
    idt_set_gate(10, (u32)isr10, 0x08, trap);
    idt_set_gate(11, (u32)isr11, 0x08, trap);
    idt_set_gate(12, (u32)isr12, 0x08, trap);
    idt_set_gate(13, (u32)isr13, 0x08, trap);
    idt_set_gate(14, (u32)isr14, 0x08, trap);
    idt_set_gate(15, (u32)isr15, 0x08, trap);
    idt_set_gate(16, (u32)isr16, 0x08, trap);
    idt_set_gate(17, (u32)isr17, 0x08, trap);
    idt_set_gate(18, (u32)isr18, 0x08, trap);
    idt_set_gate(19, (u32)isr19, 0x08, trap);
    idt_set_gate(20, (u32)isr20, 0x08, trap);
    idt_set_gate(21, (u32)isr21, 0x08, trap);
    idt_set_gate(22, (u32)isr22, 0x08, trap);
    idt_set_gate(23, (u32)isr23, 0x08, trap);
    idt_set_gate(24, (u32)isr24, 0x08, trap);
    idt_set_gate(25, (u32)isr25, 0x08, trap);
    idt_set_gate(26, (u32)isr26, 0x08, trap);
    idt_set_gate(27, (u32)isr27, 0x08, trap);
    idt_set_gate(28, (u32)isr28, 0x08, trap);
    idt_set_gate(29, (u32)isr29, 0x08, trap);
    idt_set_gate(30, (u32)isr30, 0x08, trap);
    idt_set_gate(31, (u32)isr31, 0x08, trap);

    /* Hardware IRQs (INT 32-47) — interrupt gate, ring 0 */
    idt_set_gate(32, (u32)isr32, 0x08, trap);
    idt_set_gate(33, (u32)isr33, 0x08, trap);
    idt_set_gate(34, (u32)isr34, 0x08, trap);
    idt_set_gate(35, (u32)isr35, 0x08, trap);
    idt_set_gate(36, (u32)isr36, 0x08, trap);
    idt_set_gate(37, (u32)isr37, 0x08, trap);
    idt_set_gate(38, (u32)isr38, 0x08, trap);
    idt_set_gate(39, (u32)isr39, 0x08, trap);
    idt_set_gate(40, (u32)isr40, 0x08, trap);
    idt_set_gate(41, (u32)isr41, 0x08, trap);
    idt_set_gate(42, (u32)isr42, 0x08, trap);
    idt_set_gate(43, (u32)isr43, 0x08, trap);
    idt_set_gate(44, (u32)isr44, 0x08, trap);
    idt_set_gate(45, (u32)isr45, 0x08, trap);
    idt_set_gate(46, (u32)isr46, 0x08, trap);
    idt_set_gate(47, (u32)isr47, 0x08, trap);

    /* System call (INT 0x80) — interrupt gate, ring 0 */
    idt_set_gate(128, (u32)isr128, 0x08, trap);

    idt_load();
}

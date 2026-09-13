#ifndef IDT_H
#define IDT_H

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;

typedef struct {
    u16 offset_low;
    u16 selector;
    u8  zero;
    u8  type_attr;
    u16 offset_high;
} __attribute__((packed)) idt_entry_t;

typedef struct {
    u16 limit;
    u32 base;
} __attribute__((packed)) idtr_t;

typedef struct {
    u32 gs, fs, es, ds;
    u32 edi, esi, ebp, esp;
    u32 ebx, edx, ecx, eax;
    u32 int_number, error_code;
    u32 eip, cs, eflags;
} __attribute__((packed)) registers_t;

void idt_set_gate(u8 num, u32 base, u16 sel, u8 flags);
void idt_install(void);

#endif

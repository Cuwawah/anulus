#ifndef IRQ_H
#define IRQ_H

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;

#include "idt.h"

typedef void (*irq_handler_t)(registers_t *regs);

void irq_init(void);
void irq_register(u8 irq, irq_handler_t handler);
void irq_enable(u8 irq);
void irq_disable(u8 irq);
void irq_handler(registers_t *regs);

#endif

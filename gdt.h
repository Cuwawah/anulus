#ifndef GDT_H
#define GDT_H

#include "idt.h"

/* ── GDT segment selectors ───────────────────────────────────── */
#define GDT_NULL    0x00
#define GDT_KCODE   0x08   /* Ring 0 code */
#define GDT_KDATA   0x10   /* Ring 0 data */
#define GDT_UCODE   0x18   /* Ring 3 code */
#define GDT_UDATA   0x20   /* Ring 3 data */
#define GDT_TSS     0x28   /* Task State Segment */

/* ── GDT entry ────────────────────────────────────────────────── */
typedef struct {
    u16 limit_low;
    u16 base_low;
    u8  base_mid;
    u8  access;
    u8  granularity;
    u8  base_high;
} __attribute__((packed)) gdt_entry_t;

typedef struct {
    u16 limit;
    u32 base;
} __attribute__((packed)) gdtr_t;

/* ── Task State Segment ───────────────────────────────────────── */
typedef struct {
    u32 prev_tss;
    u32 esp0;        /* Ring 0 stack pointer */
    u32 ss0;         /* Ring 0 stack segment */
    u32 esp1;
    u32 ss1;
    u32 esp2;
    u32 ss2;
    u32 cr3;
    u32 eip;
    u32 eflags;
    u32 eax, ecx, edx, ebx, esp, ebp, esi, edi;
    u32 es, cs, ss, ds, fs, gs;
    u32 ldt;
    u16 trap;
    u16 iopb_offset;
} __attribute__((packed)) tss_t;

/* ── API ──────────────────────────────────────────────────────── */
void gdt_init(void);
void gdt_install_tss(u32 kernel_stack);

/* TSS pointer for context_switch.s */
extern tss_t *gdt_tss_ptr;

#endif

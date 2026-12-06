#include "gdt.h"

static gdt_entry_t gdt[6];
static gdtr_t      gdtr;
static tss_t       tss;

/* Global pointer to TSS — used by context_switch.s to update esp0 */
tss_t *gdt_tss_ptr = 0;

static void gdt_set_gate(int index, u32 base, u32 limit, u8 access, u8 gran) {
    gdt[index].base_low    = base & 0xFFFF;
    gdt[index].base_mid    = (base >> 16) & 0xFF;
    gdt[index].base_high   = (base >> 24) & 0xFF;
    gdt[index].limit_low   = limit & 0xFFFF;
    gdt[index].granularity  = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    gdt[index].access      = access;
}

static inline void lgdt(void *gdt_ptr) {
    asm volatile("lgdt (%0)" : : "r"(gdt_ptr) : "memory");
}

static inline void ltr(u16 sel) {
    asm volatile("ltr %0" : : "r"(sel));
}

void gdt_init(void) {
    /* Null descriptor */
    gdt_set_gate(0, 0, 0, 0, 0);

    /* Ring 0 code: base=0, limit=4GB, execute/read */
    gdt_set_gate(1, 0, 0xFFFFF,
                 0x9A,                     /* present, ring 0, code, readable */
                 0xCF);                    /* 4KB granularity, 32-bit */

    /* Ring 0 data: base=0, limit=4GB, read/write */
    gdt_set_gate(2, 0, 0xFFFFF,
                 0x92,                     /* present, ring 0, data, writable */
                 0xCF);

    /* Ring 3 code: base=0, limit=4GB, execute/read */
    gdt_set_gate(3, 0, 0xFFFFF,
                 0xFA,                     /* present, ring 3, code, readable */
                 0xCF);

    /* Ring 3 data: base=0, limit=4GB, read/write */
    gdt_set_gate(4, 0, 0xFFFFF,
                 0xF2,                     /* present, ring 3, data, writable */
                 0xCF);

    /* TSS — filled in by gdt_install_tss */
    gdt_set_gate(5, 0, 0, 0, 0);

    gdtr.limit = sizeof(gdt) - 1;
    gdtr.base  = (u32)&gdt;
    lgdt(&gdtr);

    /* Reload segment registers */
    asm volatile(
        "ljmp $0x08, $.reload_cs\n"
        ".reload_cs:\n"
        "mov $0x10, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        "mov %%ax, %%ss\n"
        : : : "eax", "memory"
    );
}

void gdt_install_tss(u32 kernel_stack) {
    u32 base = (u32)&tss;
    u32 limit = sizeof(tss) - 1;

    gdt_set_gate(5, base, limit,
                 0x89,                     /* present, ring 0, 32-bit TSS (available) */
                 0x00);                    /* byte granularity */

    /* Zero out TSS */
    u8 *dst = (u8 *)&tss;
    for (u32 i = 0; i < sizeof(tss); i++) dst[i] = 0;

    /* Set Ring 0 stack for when we enter from Ring 3 */
    tss.ss0  = GDT_KDATA;
    tss.esp0 = kernel_stack;

    /* I/O permission bitmap offset = sizeof(tss) (none mapped) */
    tss.iopb_offset = sizeof(tss);

    /* Reload GDT again so TSS descriptor takes effect */
    lgdt(&gdtr);

    /* Load TSS selector */
    ltr(GDT_TSS);

    /* Export TSS pointer for context_switch.s */
    gdt_tss_ptr = &tss;
}

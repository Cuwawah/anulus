#ifndef VMM_H
#define VMM_H

#include "idt.h"

#define PAGE_SIZE 4096

/* ── Page table entry flags ──────────────────────────────────── */
#define PAGE_PRESENT       0x001
#define PAGE_RW            0x002
#define PAGE_USER          0x004
#define PAGE_WRITETHROUGH  0x008
#define PAGE_CACHEDISABLE  0x010
#define PAGE_ACCESSED      0x020
#define PAGE_DIRTY         0x040
#define PAGE_4MB           0x080
#define PAGE_GLOBAL        0x100

/* ── Virtual address decomposition ───────────────────────────── */
#define PAGE_DIR_INDEX(addr)    ((addr) >> 22)
#define PAGE_TABLE_INDEX(addr)  (((addr) >> 12) & 0x3FF)
#define PAGE_FRAME(addr)        ((addr) & 0xFFFFF000)

/* ── Core paging functions ───────────────────────────────────── */
void vmm_init(u32 total_mem_kb);
void vmm_map_page_pd(u32 pd_phys, u32 virt, u32 phys, u32 flags);
void vmm_unmap_page_pd(u32 pd_phys, u32 virt);
void vmm_map_page(u32 virt, u32 phys, u32 flags);
void vmm_unmap_page(u32 virt);
int  vmm_is_mapped(u32 virt);
u32  vmm_get_physical(u32 virt);
u32  vmm_get_kernel_pd(void);
u32  vmm_get_table_count(void);
u32  vmm_clone_pd(void);
void vmm_free_pd(u32 pd_phys);

/* ── Inline assembly helpers ─────────────────────────────────── */
static inline void invlpg(u32 addr) {
    asm volatile("invlpg (%0)" : : "r"(addr) : "memory");
}

static inline void load_cr3(u32 pd_phys) {
    asm volatile("mov %0, %%cr3" : : "r"(pd_phys) : "memory");
}

static inline void enable_paging(void) {
    u32 cr0;
    asm volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000;
    asm volatile("mov %0, %%cr0" : : "r"(cr0) : "memory");
}

static inline u32 read_cr2(void) {
    u32 val;
    asm volatile("mov %%cr2, %0" : "=r"(val));
    return val;
}

static inline u32 read_cr3(void) {
    u32 val;
    asm volatile("mov %%cr3, %0" : "=r"(val));
    return val;
}

#endif

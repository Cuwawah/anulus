#include "vmm.h"
#include "pmm.h"

static u32 *kernel_pd = 0;
static u32  pt_count  = 0;

static void zero_page(void *addr) {
    u32 *p = (u32 *)addr;
    for (int i = 0; i < 1024; i++)
        p[i] = 0;
}

static void map_region_4mb(u32 pd_index, u32 base_phys, u32 flags) {
    u32 pt_phys = pmm_alloc_page();
    if (!pt_phys) return;

    u32 *pt = (u32 *)pt_phys;
    zero_page(pt);

    for (int i = 0; i < 1024; i++) {
        u32 phys = base_phys + (u32)i * PAGE_SIZE;
        pt[i] = phys | flags;
    }

    kernel_pd[pd_index] = pt_phys | PAGE_PRESENT | PAGE_RW;
    pt_count++;
}

void vmm_init(u32 total_mem_kb) {
    u32 pd_phys = pmm_alloc_page();
    kernel_pd = (u32 *)pd_phys;
    zero_page(kernel_pd);

    u32 total_mem_bytes = (u32)total_mem_kb * 1024u;
    u32 num_pd_entries = (total_mem_bytes + 0x3FFFFF) / 0x400000;

    for (u32 i = 0; i < num_pd_entries; i++) {
        map_region_4mb(i, i * 0x400000,
                       PAGE_PRESENT | PAGE_RW | PAGE_WRITETHROUGH);
    }

    load_cr3(pd_phys);
    enable_paging();
    load_cr3(pd_phys);
}

u32 vmm_get_kernel_pd(void)  { return (u32)kernel_pd; }
u32 vmm_get_table_count(void) { return pt_count; }

u32 vmm_clone_pd(void) {
    u32 new_pd_phys = pmm_alloc_page();
    if (!new_pd_phys) return 0;

    u32 *new_pd = (u32 *)new_pd_phys;
    for (int i = 0; i < 1024; i++)
        new_pd[i] = kernel_pd[i];

    return new_pd_phys;
}

void vmm_free_pd(u32 pd_phys) {
    /* Never free the kernel's own page directory */
    if (pd_phys == (u32)kernel_pd)
        return;

    /* Free the PD page itself (page tables are shared with kernel, not freed) */
    pmm_free_page(pd_phys);
}

void vmm_map_page_pd(u32 pd_phys, u32 virt, u32 phys, u32 flags) {
    u32 *pd = (u32 *)pd_phys;
    u32 pd_idx = PAGE_DIR_INDEX(virt);
    u32 pt_idx = PAGE_TABLE_INDEX(virt);

    if (!(pd[pd_idx] & PAGE_PRESENT)) {
        u32 pt_phys = pmm_alloc_page();
        u32 *pt = (u32 *)pt_phys;
        zero_page(pt);
        pd[pd_idx] = pt_phys | PAGE_PRESENT | PAGE_RW;
        pt_count++;
    }

    u32 *pt = (u32 *)(pd[pd_idx] & 0xFFFFF000);
    pt[pt_idx] = (phys & 0xFFFFF000) | (flags & 0xFFF);
    invlpg(virt);
}

void vmm_unmap_page_pd(u32 pd_phys, u32 virt) {
    u32 *pd = (u32 *)pd_phys;
    u32 pd_idx = PAGE_DIR_INDEX(virt);
    u32 pt_idx = PAGE_TABLE_INDEX(virt);

    if (!(pd[pd_idx] & PAGE_PRESENT))
        return;

    u32 *pt = (u32 *)(pd[pd_idx] & 0xFFFFF000);
    pt[pt_idx] = 0;
    invlpg(virt);
}

/* Convenience wrappers using kernel_pd */
void vmm_map_page(u32 virt, u32 phys, u32 flags) {
    vmm_map_page_pd((u32)kernel_pd, virt, phys, flags);
}

void vmm_unmap_page(u32 virt) {
    vmm_unmap_page_pd((u32)kernel_pd, virt);
}

int vmm_is_mapped(u32 virt) {
    u32 pd_idx = PAGE_DIR_INDEX(virt);
    u32 pt_idx = PAGE_TABLE_INDEX(virt);

    if (!(kernel_pd[pd_idx] & PAGE_PRESENT))
        return 0;

    u32 *pt = (u32 *)(kernel_pd[pd_idx] & 0xFFFFF000);
    return (pt[pt_idx] & PAGE_PRESENT) != 0;
}

u32 vmm_get_physical(u32 virt) {
    u32 pd_idx = PAGE_DIR_INDEX(virt);
    u32 pt_idx = PAGE_TABLE_INDEX(virt);

    if (!(kernel_pd[pd_idx] & PAGE_PRESENT))
        return 0;

    u32 *pt = (u32 *)(kernel_pd[pd_idx] & 0xFFFFF000);
    if (!(pt[pt_idx] & PAGE_PRESENT))
        return 0;

    return pt[pt_idx] & 0xFFFFF000;
}

#ifndef PMM_H
#define PMM_H

#include "idt.h"

#define PAGE_SIZE 4096

void     pmm_init(u32 total_mem_kb);
u32      pmm_alloc_page(void);
void     pmm_free_page(u32 page_addr);
u32      pmm_get_total_frames(void);
u32      pmm_get_used_frames(void);

#endif

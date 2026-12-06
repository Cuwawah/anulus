#include "pmm.h"

/* ── Bitmap-based physical page allocator ──────────────────────
 * Each bit represents one 4KB frame.  1 = used, 0 = free.
 * Bitmap is placed just after the kernel image, page-aligned.
 * Frames 0-255 (first 1MB) are always reserved.
 * Frames 256+ (1MB onwards) are available for allocation.
 */

extern char _kernel_end[];

static u32 *bitmap       = 0;
static u32  total_frames = 0;
static u32  used_frames  = 0;

/* ── bitmap helpers ──────────────────────────────────────────── */

static inline void bitmap_set(u32 frame) {
    bitmap[frame / 32] |= (1u << (frame % 32));
}

static inline void bitmap_clear(u32 frame) {
    bitmap[frame / 32] &= ~(1u << (frame % 32));
}

static inline int bitmap_test(u32 frame) {
    return bitmap[frame / 32] & (1u << (frame % 32));
}

/* ── public API ──────────────────────────────────────────────── */

void pmm_init(u32 total_mem_kb) {
    total_frames = (total_mem_kb * 1024) / PAGE_SIZE;
    used_frames  = total_frames;          /* mark all as used initially */

    /* Place bitmap after the kernel, page-aligned.  A fixed address
     * (0x20000) lands inside .text once the kernel exceeds 64 KB. */
    u32 bitmap_addr = ((u32)_kernel_end + 0xFFF) & ~0xFFFu;
    bitmap = (u32 *)bitmap_addr;

    /* Fill bitmap with 1s (all frames used) */
    u32 bitmap_words = (total_frames + 31) / 32;
    for (u32 i = 0; i < bitmap_words; i++)
        bitmap[i] = 0xFFFFFFFF;

    /* Free frames from 1MB onwards (frame 256) */
    u32 start_frame = 0x100000 / PAGE_SIZE;
    for (u32 f = start_frame; f < total_frames; f++) {
        bitmap_clear(f);
        used_frames--;
    }
}

u32 pmm_alloc_page(void) {
    u32 bitmap_words = (total_frames + 31) / 32;

    for (u32 i = 0; i < bitmap_words; i++) {
        if (bitmap[i] != 0xFFFFFFFF) {          /* word has a free bit */
            for (int j = 0; j < 32; j++) {
                u32 frame = i * 32 + j;
                if (frame >= total_frames)
                    return 0;                    /* end of bitmap */
                if (!bitmap_test(frame)) {
                    bitmap_set(frame);
                    used_frames++;
                    return frame * PAGE_SIZE;    /* physical address */
                }
            }
        }
    }
    return 0;                                    /* out of memory */
}

void pmm_free_page(u32 page_addr) {
    u32 frame = page_addr / PAGE_SIZE;
    if (frame < total_frames && bitmap_test(frame)) {
        bitmap_clear(frame);
        used_frames--;
    }
}

u32 pmm_get_total_frames(void) { return total_frames; }
u32 pmm_get_used_frames(void)  { return used_frames;  }

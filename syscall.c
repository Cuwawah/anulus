#include "syscall.h"
#include "process.h"
#include "pit.h"
#include "pmm.h"
#include "vmm.h"
#include "fs.h"

/* ── Port I/O ────────────────────────────────────────────────── */
static inline void outb(u16 port, u8 val) {
    asm volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline u8 inb(u16 port) {
    u8 ret;
    asm volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* ── VGA output (shared with kernel.c) ──────────────────────── */
extern void vga_putchar(char c);
extern void vga_puts(const char *s);

/* ── Serial output (COM1) ────────────────────────────────────── */
#define COM1 0x3F8

static void serial_putc(char c) {
    while ((inb(COM1 + 5) & 0x20) == 0);
    outb(COM1, (u8)c);
}

/* ── Keyboard input ──────────────────────────────────────────── */
extern int kb_has_key(void);
extern char kb_pop(void);

static char blocking_getchar(void) {
    while (!kb_has_key())
        asm volatile("hlt");
    return kb_pop();
}

/* ── String helpers ──────────────────────────────────────────── */
static void u32_to_str(u32 n, char *buf) {
    if (n == 0) { buf[0] = '0'; buf[1] = 0; return; }
    char rev[16];
    int i = 0;
    while (n) { rev[i++] = '0' + n % 10; n /= 10; }
    int j = 0;
    while (i--) buf[j++] = rev[i];
    buf[j] = 0;
}

/* ── Dispatch table (all handlers have same signature) ───────── */

typedef u32 (*syscall_fn)(u32, u32, u32, u32, u32);

static u32 sys_exit(u32 pid, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    if (pid == 0) process_exit(); else process_kill(pid);
    return 0;
}

static u32 sys_getpid(u32 b1, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b1; (void)b2; (void)b3; (void)b4; (void)b5;
    return process_get_pid();
}

static u32 sys_write(u32 fd, u32 buf, u32 len, u32 b4, u32 b5) {
    (void)b4; (void)b5;
    const char *b = (const char *)buf;
    for (u32 i = 0; i < len; i++) {
        if (fd == 1)
            vga_putchar(b[i]);
        else if (fd == 2)
            serial_putc(b[i]);
    }
    return len;
}

static u32 sys_read(u32 fd, u32 buf, u32 len, u32 b4, u32 b5) {
    (void)b4; (void)b5;
    char *b = (char *)buf;

    /* fd 0: keyboard */
    if (fd == 0) {
        u32 i;
        for (i = 0; i < len; i++) {
            b[i] = blocking_getchar();
            if (b[i] == '\n') { i++; break; }
        }
        return i;
    }

    /* fd >= 2: read from open file */
    if (fd >= 2) {
        fd_entry_t *fde = process_fd_get((int)fd);
        if (!fde) return (u32)-1;
        if (fde->offset >= fde->size_bytes) return 0;
        u32 to_read = len;
        if (to_read > fde->size_bytes - fde->offset)
            to_read = fde->size_bytes - fde->offset;
        int n = fs_read_file(fde->start_sector, fde->offset, to_read,
                             (u8 *)b, to_read);
        if (n < 0) return (u32)-1;
        fde->offset += (u32)n;
        return (u32)n;
    }

    /* fd 1: VGA is write-only */
    return 0;
}

static u32 sys_yield(u32 b1, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b1; (void)b2; (void)b3; (void)b4; (void)b5;
    process_yield();
    return 0;
}

static u32 sys_sleep(u32 ms, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    pit_sleep(ms);
    return 0;
}

static u32 sys_get_ticks(u32 b1, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b1; (void)b2; (void)b3; (void)b4; (void)b5;
    return pit_get_ticks();
}

static u32 sys_ps(u32 buf, u32 bufsize, u32 b3, u32 b4, u32 b5) {
    (void)b3; (void)b4; (void)b5;
    char *b = (char *)buf;
    u32 pos = 0;
    const char *header = "PID  STATE      NAME\n";
    for (const char *p = header; *p; p++)
        if (pos < bufsize) b[pos++] = *p;
    extern process_t procs[];
    const char *state_names[] = { "CREATED", "READY", "RUNNING", "BLOCKED", "DONE" };
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i].state != PROC_DONE) {
            char buf2[16];
            u32_to_str(procs[i].pid, buf2);
            for (const char *p = buf2; *p; p++)
                if (pos < bufsize) b[pos++] = *p;
            if (procs[i].pid < 10)
                if (pos < bufsize) b[pos++] = ' ';
            if (pos < bufsize) b[pos++] = ' ';
            if (pos < bufsize) b[pos++] = ' ';
            const char *st = state_names[procs[i].state];
            for (const char *p = st; *p; p++)
                if (pos < bufsize) b[pos++] = *p;
            int slen = 0;
            for (const char *p = st; *p; p++) slen++;
            for (int j = slen; j < 11; j++)
                if (pos < bufsize) b[pos++] = ' ';
            for (const char *p = procs[i].name; *p; p++)
                if (pos < bufsize) b[pos++] = *p;
            if (pos < bufsize) b[pos++] = '\n';
        }
    }
    if (pos < bufsize) b[pos] = 0;
    return pos;
}

static u32 sys_kill(u32 pid, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    process_kill(pid);
    return 0;
}

static u32 sys_putchar(u32 c, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    vga_putchar((char)c);
    return 0;
}

static u32 sys_getchar(u32 b1, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b1; (void)b2; (void)b3; (void)b4; (void)b5;
    return (u32)blocking_getchar();
}

static u32 sys_malloc(u32 num_pages, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    u32 pd_phys = (u32)process_get_current()->page_dir;
    u32 base = 0;
    for (u32 i = 0; i < num_pages; i++) {
        u32 page = pmm_alloc_page();
        if (!page) return 0;
        vmm_map_page_pd(pd_phys, page, page, PAGE_PRESENT | PAGE_RW | PAGE_USER);
        if (i == 0) base = page;
    }
    return base;
}

static u32 sys_free(u32 addr, u32 num_pages, u32 b3, u32 b4, u32 b5) {
    (void)b3; (void)b4; (void)b5;
    u32 pd_phys = (u32)process_get_current()->page_dir;
    for (u32 i = 0; i < num_pages; i++) {
        u32 page = addr + i * PAGE_SIZE;
        vmm_unmap_page_pd(pd_phys, page);
        pmm_free_page(page);
    }
    return 0;
}

static u32 sys_get_page_size(u32 b1, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b1; (void)b2; (void)b3; (void)b4; (void)b5;
    return PAGE_SIZE;
}

static u32 sys_sbrk(u32 incr, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    process_t *cur = process_get_current();
    if (!cur) return 0;
    if (!cur->user) return 0;
    if ((int)incr < 0) return cur->heap_brk;
    u32 old_brk = cur->heap_brk;
    u32 new_brk = old_brk + incr;
    /* map any new pages covering [old_brk, new_brk) */
    u32 pd_phys = (u32)cur->page_dir;
    u32 start_page = old_brk & 0xFFFFF000;
    u32 end_page = (new_brk + PAGE_SIZE - 1) & 0xFFFFF000;
    for (u32 p = start_page; p < end_page; p += PAGE_SIZE) {
        if (!vmm_is_mapped(p)) {
            u32 phys = pmm_alloc_page();
            if (!phys) break;
            vmm_map_page_pd(pd_phys, p, phys, PAGE_PRESENT | PAGE_RW | PAGE_USER);
        }
    }
    cur->heap_brk = new_brk;
    return old_brk;
}

/* ── sys_open: ebx = filename pointer → returns fd or -1 ─────────── */
static u32 sys_open(u32 name_ptr, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    const char *name = (const char *)name_ptr;
    u32 start_sector, size_bytes;
    if (!fs_find_file(name, &start_sector, &size_bytes))
        return (u32)-1;
    int fd = process_fd_alloc();
    if (fd < 0) return (u32)-1;
    fd_entry_t *fde = process_fd_get(fd);
    fde->start_sector = start_sector;
    fde->size_bytes = size_bytes;
    fde->offset = 0;
    return (u32)fd;
}

/* ── sys_close: ebx = fd → returns 0 ─────────────────────────────── */
static u32 sys_close(u32 fd, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    process_fd_free((int)fd);
    return 0;
}

/* ── sys_exec: ebx = filename pointer → loads program from FS,      */
/*            creates a ring-3 user process, returns pid or 0 ─────── */
static u32 sys_exec(u32 name_ptr, u32 b2, u32 b3, u32 b4, u32 b5) {
    (void)b2; (void)b3; (void)b4; (void)b5;
    const char *name = (const char *)name_ptr;
    u32 start_sector, size_bytes;
    if (!fs_find_file(name, &start_sector, &size_bytes))
        return 0;
    if (size_bytes == 0 || size_bytes > PAGE_SIZE)
        return 0;

    /* Allocate a temporary page to hold the file while we create the proc */
    u32 tmp_phys = pmm_alloc_page();
    if (!tmp_phys) return 0;

    if (fs_read_file(start_sector, 0, size_bytes, (u8 *)tmp_phys, size_bytes) < 0) {
        pmm_free_page(tmp_phys);
        return 0;
    }

    u32 pid = process_create_user_blob(name, (u8 *)tmp_phys, size_bytes);
    pmm_free_page(tmp_phys);
    return pid;
}

/* ── Dispatch table ──────────────────────────────────────────── */

static syscall_fn syscall_table[SYSCALL_MAX] = {
    [SYS_EXIT]          = sys_exit,
    [SYS_GETPID]        = sys_getpid,
    [SYS_WRITE]         = sys_write,
    [SYS_READ]          = sys_read,
    [SYS_YIELD]         = sys_yield,
    [SYS_SLEEP]         = sys_sleep,
    [SYS_GET_TICKS]     = sys_get_ticks,
    [SYS_PS]            = sys_ps,
    [SYS_KILL]          = sys_kill,
    [SYS_PUTCHAR]       = sys_putchar,
    [SYS_GETCHAR]       = sys_getchar,
    [SYS_MALLOC]        = sys_malloc,
    [SYS_FREE]          = sys_free,
    [SYS_GET_PAGE_SIZE] = sys_get_page_size,
    [SYS_SBRK]          = sys_sbrk,
    [SYS_OPEN]          = sys_open,
    [SYS_CLOSE]         = sys_close,
    [SYS_EXEC]          = sys_exec,
};

/* ── Main handler (called from INT 0x80 ISR) ─────────────────── */

void syscall_handler(registers_t *regs) {
    u32 num = regs->eax;
    if (num >= SYSCALL_MAX) {
        regs->eax = (u32)-1;
        return;
    }
    regs->eax = syscall_table[num](
        regs->ebx, regs->ecx, regs->edx, regs->esi, regs->edi
    );

    /* Drain deferred preemption (quantum expired while in ring 0) */
    if (need_resched) {
        need_resched = 0;
        process_yield();
    }
}

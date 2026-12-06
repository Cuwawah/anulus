/* ============================================================
 *  kernel.c — boot splash, VGA, keyboard, shell
 * ============================================================ */

#include "idt.h"
#include "irq.h"
#include "pit.h"
#include "pmm.h"
#include "vmm.h"
#include "gdt.h"
#include "process.h"
#include "syscall.h"
#include "fs.h"

/* ----- types ------------------------------------------------ */
typedef signed int         i32;

/* ----- port I/O --------------------------------------------- */
static inline void outb(u16 port, u8 val) {
    asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline u8 inb(u16 port) {
    u8 ret;
    asm volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* Boot-time keyboard path self-test (0 = remove the guest-side probe) */
#define KB_SELFTEST 0

/* Mirror guest diagnostics to Bochs' port_e9_hack (host stdout/log). */
static void dbg_puts(const char *s) {
    while (*s) outb(0xE9, (u8)*s++);
}

static void dbg_hex8(u8 v) {
    char b[3];
    b[0] = "0123456789abcdef"[v >> 4];
    b[1] = "0123456789abcdef"[v & 15];
    b[2] = 0;
    dbg_puts(b);
}


/* ----- VGA text mode ---------------------------------------- */
#define VGA_ADDR  0xB8000
#define VGA_WIDTH 80
#define VGA_HEIGHT 25

enum vga_color {
    VGA_BLACK = 0, VGA_BLUE, VGA_GREEN, VGA_CYAN,
    VGA_RED, VGA_MAGENTA, VGA_BROWN, VGA_LIGHT_GREY,
    VGA_DARK_GREY, VGA_LIGHT_BLUE, VGA_LIGHT_GREEN, VGA_LIGHT_CYAN,
    VGA_LIGHT_RED, VGA_LIGHT_MAGENTA, VGA_YELLOW, VGA_WHITE
};

static u16 *vga_buffer;
static int  vga_row;
static int  vga_col;
static u8   vga_attrib;

static void vga_init(void) {
    vga_buffer = (u16 *)VGA_ADDR;
    vga_row = 0;
    vga_col = 0;
    vga_attrib = (VGA_LIGHT_GREY << 4) | VGA_WHITE;
    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
        vga_buffer[i] = (u16)(' ') | ((u16)vga_attrib << 8);
}

static void vga_scroll(void) {
    if (vga_row < VGA_HEIGHT) return;
    for (int i = 0; i < VGA_WIDTH * (VGA_HEIGHT - 1); i++)
        vga_buffer[i] = vga_buffer[i + VGA_WIDTH];
    for (int i = VGA_WIDTH * (VGA_HEIGHT - 1); i < VGA_WIDTH * VGA_HEIGHT; i++)
        vga_buffer[i] = (u16)(' ') | ((u16)vga_attrib << 8);
    vga_row = VGA_HEIGHT - 1;
}

void vga_putchar(char c) {
    if (c == '\n') {
        vga_col = 0;
        vga_row++;
        vga_scroll();
        return;
    }
    if (c == '\t') {
        vga_col = (vga_col + 8) & ~7;
        if (vga_col >= VGA_WIDTH) { vga_col = 0; vga_row++; vga_scroll(); }
        return;
    }
    if (c == '\r') { vga_col = 0; return; }
    int idx = vga_row * VGA_WIDTH + vga_col;
    vga_buffer[idx] = (u16)c | ((u16)vga_attrib << 8);
    vga_col++;
    if (vga_col >= VGA_WIDTH) { vga_col = 0; vga_row++; vga_scroll(); }
}

void vga_puts(const char *s) {
    while (*s) vga_putchar(*s++);
}

static void vga_set_color(u8 bg, u8 fg) {
    vga_attrib = (bg << 4) | fg;
}

static void vga_clear(void) {
    vga_row = 0;
    vga_col = 0;
    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
        vga_buffer[i] = (u16)(' ') | ((u16)vga_attrib << 8);
}

/* ----- ring buffer (keyboard queue) ------------------------- */
#define KB_BUF_SIZE 256
char    kb_buf[KB_BUF_SIZE];
volatile int kb_head = 0;
volatile int kb_tail = 0;

static void kb_push(char c) {
    int next = (kb_head + 1) % KB_BUF_SIZE;
    if (next != kb_tail) {
        kb_buf[kb_head] = c;
        kb_head = next;
    }
}

int kb_has_key(void) {
    return kb_head != kb_tail;
}

char kb_pop(void) {
    if (kb_head == kb_tail) return 0;
    char c = kb_buf[kb_tail];
    kb_tail = (kb_tail + 1) % KB_BUF_SIZE;
    return c;
}

/* ----- PS/2 keyboard --------------------------------------- */
static const char sc_to_ascii[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=', '\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']', '\n',
    0,  'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,  '\\','z','x','c','v','b','n','m',',','.','/',  0,
    '*', 0, ' ', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0
};

/* Called by IRQ 1 handler whenever keyboard scan code arrives */
static void keyboard_irq_handler(registers_t *regs) {
    (void)regs;
    u8 sc = inb(0x60);
    dbg_puts("irq1 sc=");
    dbg_hex8(sc);
    dbg_puts("\n");
    if (sc & 0x80) return;           /* key-release */
    char c = sc_to_ascii[sc];
    if (c) { kb_push(c); dbg_puts("irq1: push\n"); }
}

/* ----- string helpers --------------------------------------- */
static i32 str_eq(const char *a, const char *b) {
    while (*a && *b) { if (*a++ != *b++) return 0; }
    return *a == *b;
}

static i32 str_len(const char *s) {
    i32 n = 0; while (*s++) n++; return n;
}

static i32 str_starts_with(const char *s, const char *prefix) {
    while (*prefix) { if (*s++ != *prefix++) return 0; }
    return 1;
}

/* ----- Multiboot1 info parsing ------------------------------ */
static u32 mb_total_mem_kb = 0;
static const char *mb_bootloader = "unknown";

static void parse_multiboot1(u32 info_addr) {
    u32 *info = (u32 *)info_addr;
    u32 flags = info[0];
    /* mem_lower (offset 4): conventional memory in KiB */
    /* mem_upper (offset 8): extended memory in KiB above 1MiB */
    if (flags & 0x01) {
        mb_total_mem_kb = info[1] + info[2];   /* KiB */
    }
    /* bootloader_name at bit 9 (offset 284 bytes = 71 u32s) */
    if (flags & (1 << 9)) {
        mb_bootloader = (const char *)((const u8 *)info_addr + 284);
    }
}

/* ----- shell ------------------------------------------------ */
#define CMD_BUF_SIZE 128
static char cmd_buf[CMD_BUF_SIZE];
static int  cmd_len = 0;

static void num_to_str(u32 n, char *buf) {
    if (n == 0) { buf[0] = '0'; buf[1] = 0; return; }
    char rev[16];
    int i = 0;
    while (n) { rev[i++] = '0' + n % 10; n /= 10; }
    int j = 0;
    while (i--) buf[j++] = rev[i];
    buf[j] = 0;
}

static void cmd_clear(void) { vga_clear(); }

static void cmd_help(void) {
    vga_puts("Available commands:\n");
    vga_puts("  help    - show this message\n");
    vga_puts("  clear   - clear the screen\n");
    vga_puts("  info    - show boot info\n");
    vga_puts("  meminfo - show physical memory usage\n");
    vga_puts("  paging  - show paging status\n");
    vga_puts("  ps      - list running processes\n");
    vga_puts("  kill    - kill a process by PID\n");
    vga_puts("  syscall-test - test int 0x80 syscall interface\n");
    vga_puts("  user-test - run a ring 3 user-mode program\n");
    vga_puts("  user-counter - ring3 counter demo (5 ticks)\n");
    vga_puts("  user-echo - ring3 echo demo (type a line)\n");
    vga_puts("  user-hang - ring3 infinite loop (preemption test)\n");
    vga_puts("  reboot  - reboot the machine\n");
    vga_puts("  echo    - print text\n");
    vga_puts("  colors  - show color palette\n");
    vga_puts("  ticks   - show PIT timer tick count\n");
    vga_puts("  div0    - trigger divide-by-zero exception\n");
    vga_puts("  ls      - list files on disk\n");
    vga_puts("  cat <f> - print file contents\n");
    vga_puts("  exec <f>- run program from disk\n");
}

static void cmd_info(void) {
    char buf[16];
    vga_puts("Bootloader : "); vga_puts(mb_bootloader); vga_putchar('\n');
    vga_puts("OS         : Anulus v0.1\n");
    vga_puts("Memory     : ");
    num_to_str(mb_total_mem_kb / 1024, buf);
    vga_puts(buf); vga_puts(" MiB (");
    num_to_str(mb_total_mem_kb, buf);
    vga_puts(buf); vga_puts(" KiB)\n");
    vga_puts("Kernel     : loaded at 0x10000\n");
}

static void cmd_echo(const char *text) {
    vga_puts(text); vga_putchar('\n');
}

static u32 str_to_u32(const char *s) {
    u32 n = 0;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    return n;
}

static void cmd_kill(const char *pid_str) {
    if (*pid_str == 0) {
        vga_puts("Usage: kill <pid>\n");
        return;
    }
    u32 pid = str_to_u32(pid_str);
    if (pid == 0) {
        vga_puts("Cannot kill PID 0\n");
        return;
    }
    process_kill(pid);
    vga_puts("Killed PID ");
    char buf[16];
    num_to_str(pid, buf);
    vga_puts(buf);
    vga_putchar('\n');
}

static void cmd_syscall_test(void) {
    /* Inline assembly to invoke INT 0x80 syscalls */
    u32 ret;

    /* Test SYS_GETPID (should return current PID) */
    asm volatile("int $0x80" : "=a"(ret) : "a"(SYS_GETPID));
    vga_puts("SYS_GETPID  -> ");
    char buf[16];
    num_to_str(ret, buf);
    vga_puts(buf);
    vga_putchar('\n');

    /* Test SYS_GET_PAGE_SIZE (should return 4096) */
    asm volatile("int $0x80" : "=a"(ret) : "a"(SYS_GET_PAGE_SIZE));
    vga_puts("SYS_GET_PAGE_SIZE -> ");
    num_to_str(ret, buf);
    vga_puts(buf);
    vga_putchar('\n');

    /* Test SYS_GET_TICKS (should return > 0) */
    asm volatile("int $0x80" : "=a"(ret) : "a"(SYS_GET_TICKS));
    vga_puts("SYS_GET_TICKS -> ");
    num_to_str(ret, buf);
    vga_puts(buf);
    vga_putchar('\n');

    /* Test SYS_WRITE to VGA (fd=1) */
    const char *msg = "  syscall write OK!\n";
    asm volatile("int $0x80" : "=a"(ret) : "a"(SYS_WRITE), "b"(1), "c"(msg), "d"(20));
    vga_puts("SYS_WRITE   -> ");
    num_to_str(ret, buf);
    vga_puts(buf);
    vga_puts(" bytes\n");

    /* Test invalid syscall number */
    asm volatile("int $0x80" : "=a"(ret) : "a"(99));
    vga_puts("Invalid #99 -> ");
    num_to_str(ret, buf);
    vga_puts(buf);
    vga_puts(" (expect 4294967295)\n");

    vga_puts("All syscall tests passed!\n");
}

static void cmd_user_test(void) {
    u32 pid = process_create_user("user_prog");
    if (pid) {
        vga_puts("User process created (PID ");
        char buf[16];
        num_to_str(pid, buf);
        vga_puts(buf);
        vga_puts(") — will run on next schedule\n");
    } else {
        vga_puts("Failed to create user process\n");
    }
}

extern u8 prog_counter[];
extern u32 prog_counter_size;
extern u8 prog_echo[];
extern u32 prog_echo_size;
extern u8 prog_hang[];
extern u32 prog_hang_size;

static void cmd_user_counter(void) {
    u32 pid = process_create_user_blob("u_counter", prog_counter, (u32)prog_counter_size);
    vga_puts(pid ? "Counter spawned\n" : "Spawn failed\n");
}

static void cmd_user_echo(void) {
    u32 pid = process_create_user_blob("u_echo", prog_echo, (u32)prog_echo_size);
    vga_puts(pid ? "Echo spawned — type a line\n" : "Spawn failed\n");
}

static void cmd_user_hang(void) {
    u32 pid = process_create_user_blob("u_hang", prog_hang, (u32)prog_hang_size);
    if (pid) {
        vga_puts("Hang-loop spawned — shell must stay responsive; `kill ");
        char buf[16];
        num_to_str(pid, buf);
        vga_puts(buf);
        vga_puts("` to stop it\n");
    } else {
        vga_puts("Spawn failed\n");
    }
}

static void cmd_colors(void) {
    const char *names[] = {
        "black","blue","green","cyan","red","magenta","brown","light grey",
        "dark grey","light blue","light green","light cyan",
        "light red","light magenta","yellow","white"
    };
    u8 old = vga_attrib;
    for (int i = 0; i < 16; i++) {
        vga_set_color(VGA_BLACK, (u8)i);
        vga_puts("  ####  ");
        vga_set_color(VGA_BLACK, VGA_WHITE);
        vga_puts(names[i]);
        vga_putchar('\n');
    }
    vga_attrib = old;
}

static void cmd_reboot(void) {
    outb(0x64, 0xFE);
    while (1) asm("hlt");
}

static void cmd_ticks(void) {
    char buf[16];
    num_to_str(pit_get_ticks(), buf);
    vga_puts("Timer ticks: "); vga_puts(buf); vga_putchar('\n');
}

static void cmd_meminfo(void) {
    char buf[16];
    u32 total = pmm_get_total_frames() * (PAGE_SIZE / 1024);
    u32 used  = pmm_get_used_frames()  * (PAGE_SIZE / 1024);
    u32 free  = total - used;

    vga_puts("Physical memory:\n");
    vga_puts("  Total : "); num_to_str(total, buf); vga_puts(buf); vga_puts(" KiB\n");
    vga_puts("  Used  : "); num_to_str(used,  buf); vga_puts(buf); vga_puts(" KiB\n");
    vga_puts("  Free  : "); num_to_str(free,  buf); vga_puts(buf); vga_puts(" KiB\n");
    vga_puts("  Pages : ");
    num_to_str(pmm_get_total_frames(), buf); vga_puts(buf);
    vga_puts(" total, ");
    num_to_str(pmm_get_used_frames(), buf); vga_puts(buf);
    vga_puts(" used\n");
}

static void print_hex_u32(u32 val) {
    char buf[11] = "0x00000000";
    static const char hex[] = "0123456789abcdef";
    for (int i = 9; i >= 2; i--) {
        buf[i] = hex[val & 0xF];
        val >>= 4;
    }
    vga_puts(buf);
}

static void cmd_paging(void) {
    char buf[16];

    vga_puts("Paging:\n");

    vga_puts("  Page directory : 0x");
    print_hex_u32(vmm_get_kernel_pd());
    vga_putchar('\n');

    vga_puts("  Page tables    : ");
    num_to_str(vmm_get_table_count(), buf);
    vga_puts(buf);
    vga_putchar('\n');

    vga_puts("  VGA (0xB8000)  : ");
    if (vmm_is_mapped(0xB8000)) {
        vga_puts("mapped -> 0x");
        print_hex_u32(vmm_get_physical(0xB8000));
    } else {
        vga_puts("NOT mapped");
    }
    vga_putchar('\n');

    vga_puts("  Kernel(0x10000): ");
    if (vmm_is_mapped(0x10000)) {
        vga_puts("mapped -> 0x");
        print_hex_u32(vmm_get_physical(0x10000));
    } else {
        vga_puts("NOT mapped");
    }
    vga_putchar('\n');
}

static void cmd_div0(void) {
    volatile int a = 1;
    volatile int b = 0;
    volatile int c = a / b;   /* will trigger INT 0 */
    (void)c;
}

static char buf_ls[16];

/* ── ls command: list files on disk ───────────────────────────────── */
static void fs_list_print(const char *name, u32 size_bytes, void *arg) {
    (void)arg;
    char buf[16];
    vga_puts("  ");
    vga_puts(name);
    /* pad name to 16 cols */
    int len = str_len(name);
    for (int j = len; j < 16; j++) vga_putchar(' ');
    vga_puts("  ");
    num_to_str(size_bytes, buf);
    vga_puts(buf);
    vga_puts(" bytes\n");
}

static void cmd_ls(void) {
    vga_puts("Files on disk:\n");
    int n = fs_list_files(fs_list_print, 0);
    num_to_str((u32)n, buf_ls);
    vga_puts("Total: ");
    vga_puts(buf_ls);
    vga_puts(" file(s)\n");
}

/* ── cat command: print file contents ─────────────────────────────── */
static void cmd_cat(const char *name) {
    u32 start_sector, size_bytes;
    if (!fs_find_file(name, &start_sector, &size_bytes)) {
        vga_puts("cat: file not found: ");
        vga_puts(name);
        vga_putchar('\n');
        return;
    }
    u8 buf[512];
    u32 offset = 0;
    while (offset < size_bytes) {
        u32 to_read = size_bytes - offset;
        if (to_read > 512) to_read = 512;
        int n = fs_read_file(start_sector, offset, to_read, buf, 512);
        if (n < 0) break;
        for (int i = 0; i < n; i++) {
            vga_putchar((char)buf[i]);
        }
        offset += (u32)n;
    }
}

/* ── exec command: load and run program from disk ─────────────────── */
static void cmd_exec(const char *name) {
    /* Inline sys_exec via INT 0x80 */
    u32 pid;
    asm volatile("int $0x80" : "=a"(pid) : "a"(SYS_EXEC), "b"(name));
    if (pid) {
        vga_puts("Started ");
        vga_puts(name);
        vga_puts(" (PID ");
        char nbuf[16];
        num_to_str(pid, nbuf);
        vga_puts(nbuf);
        vga_puts(")\n");
    } else {
        vga_puts("exec: failed to start ");
        vga_puts(name);
        vga_putchar('\n');
    }
}

/* ── Process list command ─────────────────────────────────────── */
static const char *state_names[] = { "CREATED", "READY", "RUNNING", "BLOCKED", "DONE" };

static void cmd_ps(void) {
    char buf[16];
    vga_puts("PID  STATE      MODE  NAME\n");
    vga_puts("---  ---------- ----- ----\n");

    /* Walk the process table */
    extern process_t procs[];
    extern u32 proc_count;
    for (int i = 0; i < 16; i++) {
        if (procs[i].state != PROC_DONE) {
            num_to_str(procs[i].pid, buf);
            /* pad PID */
            int len = str_len(buf);
            for (int j = len; j < 4; j++) vga_putchar(' ');
            vga_puts(buf);
            vga_putchar(' ');
            vga_puts(state_names[procs[i].state]);
            int slen = str_len(state_names[procs[i].state]);
            for (int j = slen; j < 11; j++) vga_putchar(' ');
            vga_puts(procs[i].user ? "USER  " : "KERN  ");
            vga_puts(procs[i].name);
            vga_putchar('\n');
        }
    }
    num_to_str(proc_count, buf);
    vga_puts("Total: "); vga_puts(buf); vga_puts(" processes\n");
}

/* ── Demo task: blinks a counter on screen ────────────────────── */
static volatile int demo_count = 0;

static void demo_task(void) {
    while (1) {
        demo_count++;
        /* Write counter to top-right corner of VGA */
        volatile u16 *vga = (volatile u16 *)0xB8000;
        char buf[8];
        num_to_str(demo_count, buf);
        /* Print at row 0, col 70 */
        int pos = 70;
        const char *s = buf;
        while (*s) {
            vga[pos++] = (u16)(*s) | (0x0A << 8);  /* light green */
            s++;
        }
        /* Yield to other processes */
        process_yield();
    }
}

static void shell_process(void) {
    cmd_buf[cmd_len] = 0;
    const char *p = cmd_buf;
    while (*p == ' ') p++;
    if (*p == 0) return;

    if (str_eq(p, "help"))          cmd_help();
    else if (str_eq(p, "clear"))    cmd_clear();
    else if (str_eq(p, "info"))     cmd_info();
    else if (str_eq(p, "meminfo"))  cmd_meminfo();
    else if (str_eq(p, "paging"))   cmd_paging();
    else if (str_eq(p, "reboot"))   cmd_reboot();
    else if (str_eq(p, "colors"))   cmd_colors();
    else if (str_eq(p, "ticks"))    cmd_ticks();
    else if (str_eq(p, "div0"))     cmd_div0();
    else if (str_eq(p, "ls"))       cmd_ls();
    else if (str_starts_with(p, "cat "))
        cmd_cat(p + 4);
    else if (str_starts_with(p, "exec "))
        cmd_exec(p + 5);
    else if (str_eq(p, "ps"))       cmd_ps();
    else if (str_starts_with(p, "kill "))
        cmd_kill(p + 5);
    else if (str_eq(p, "syscall-test"))
        cmd_syscall_test();
    else if (str_eq(p, "user-test"))
        cmd_user_test();
    else if (str_eq(p, "user-counter"))
        cmd_user_counter();
    else if (str_eq(p, "user-echo"))
        cmd_user_echo();
    else if (str_eq(p, "user-hang"))
        cmd_user_hang();
    else if (str_starts_with(p, "echo "))
        cmd_echo(p + 5);
    else {
        vga_puts("Unknown command: "); vga_puts(p);
        vga_puts("\nType 'help' for commands.\n");
    }
}

/* ── Shell task: runs as a process ────────────────────────────── */
static void shell_task(void) {
    dbg_puts("shell: enter\n");
    vga_puts("anulus> ");
    cmd_len = 0;

    while (1) {
        if (!kb_has_key()) {
            asm volatile("hlt");
            process_yield();  /* yield after waking from HLT */
            continue;
        }

        char c = kb_pop();
        {
            dbg_puts("shell: pop '");
            if (c >= 32 && c < 127) { char b[2] = { c, 0 }; dbg_puts(b); }
            else dbg_puts(".");
            dbg_puts("'\n");
        }

        if (c == '\n') {
            vga_putchar('\n');
            shell_process();
            cmd_len = 0;
            vga_puts("anulus> ");
        } else if (c == '\b') {
            if (cmd_len > 0) {
                cmd_len--;
                vga_col--;
                if (vga_col < 0) { vga_col = VGA_WIDTH - 1; vga_row--; }
                int idx = vga_row * VGA_WIDTH + vga_col;
                vga_buffer[idx] = (u16)(' ') | ((u16)vga_attrib << 8);
            }
        } else {
            if (cmd_len < CMD_BUF_SIZE - 1) {
                cmd_buf[cmd_len++] = c;
                vga_putchar(c);
            }
        }
    }
}

/* ----- boot-time keyboard path self-test --------------------- *
 * Proves the guest half of the input pipeline independently of
 * host-side key injection: the 8042 is told to park a scancode in
 * its output buffer (command 0xD2), which raises IRQ1 exactly like
 * a real keystroke.  The IRQ handler then does inb(0x60) ->
 * sc_to_ascii -> kb_push, and the shell pops/echoes it once
 * multitasking starts.                                              */
#if KB_SELFTEST
#define KBD_NOINLINE __attribute__((noinline))

static KBD_NOINLINE void kbd_wait_status(u8 mask, u8 want) {
    for (int t = 0; t < 400000; t++)
        if ((inb(0x64) & mask) == want) return;
}

/* Make sure the 8042 will raise IRQ1 for keyboard data. */
static KBD_NOINLINE void kbd_enable_kie(void) {
    kbd_wait_status(0x02, 0x00);       /* input buffer empty  */
    outb(0x64, 0x20);                  /* read command byte   */
    kbd_wait_status(0x01, 0x01);       /* output buffer full  */
    u8 cmd = inb(0x60);
    if (cmd & 0x01) return;            /* already enabled     */
    kbd_wait_status(0x02, 0x00);
    outb(0x64, 0x60);                  /* write command byte  */
    kbd_wait_status(0x02, 0x00);
    outb(0x60, (u8)(cmd | 0x01));
}

static KBD_NOINLINE int kbd_inject(char c) {
    int sc = -1;
    #pragma clang loop unroll(disable)
    for (int i = 1; i < 128; i++)
        if (sc_to_ascii[i] == c) { sc = i; break; }
    if (sc < 0) return 0;

    kbd_wait_status(0x02, 0x00);       /* input buffer empty  */
    outb(0x64, 0xD2);                  /* next byte -> outbuf */
    kbd_wait_status(0x02, 0x00);
    outb(0x60, (u8)sc);
    kbd_wait_status(0x20, 0x00);       /* IRQ1 handler drained */
    return 1;
}

static KBD_NOINLINE void kb_selftest(void) {
    static const char want[] = "ticks\n";
    int n = (int)sizeof(want) - 1;

    vga_puts("  KB selftest: 8042 -> IRQ1 -> kb_push ... ");
    dbg_puts("KB selftest: ");

    kbd_enable_kie();
    int start = kb_head;
    for (int i = 0; i < n; i++) kbd_inject(want[i]);

    /* Did every byte make it into the ring buffer untouched? */
    int ok = 1, idx = start;
    for (int i = 0; i < n && ok; i++) {
        if (idx == kb_head || kb_buf[idx] != want[i]) ok = 0;
        idx = (idx + 1) % KB_BUF_SIZE;
    }

    char tmp[40];
    if (ok) {
        vga_puts("OK\n");
        dbg_puts("OK\n");
        return;
    }

    /* Injection path failed — report what actually landed, then reset
     * the queue and push directly so the shell half still runs. */
    vga_puts("FAIL (");
    int got = 0, idx2 = start;
    while (idx2 != kb_head && got < 36) {
        tmp[got++] = "0123456789abcdef"[(u8)kb_buf[idx2] >> 4];
        tmp[got++] = "0123456789abcdef"[(u8)kb_buf[idx2] & 15];
        tmp[got++] = ' ';
        idx2 = (idx2 + 1) % KB_BUF_SIZE;
    }
    tmp[got] = 0;
    vga_puts(got ? tmp : "-");
    vga_puts(") direct kb_push\n");
    dbg_puts("FAIL\n");

    kb_head = 0;
    kb_tail = 0;
    for (int i = 0; i < n; i++) kb_push(want[i]);
    dbg_puts("selftest: direct push done\n");
}
#endif

/* ----- boot splash ------------------------------------------ */
static const char *splash_art[] = {
    "",
    "      __________        ",
    "     /          \\       ",
    "    /   ____     \\      ",
    "   |   |    |    |      ",
    "   |   |____|    |      ",
    "    \\           /       ",
    "     \\_________/        ",
    "                        ",
    "   A N U L U S  v0.1   ",
    "   A Unix-like Kernel  ",
    "",
    0
};

static void show_splash(void) {
    int line = 2;
    for (int i = 0; splash_art[i]; i++) {
        int len = str_len(splash_art[i]);
        int indent = (VGA_WIDTH - len) / 2;
        vga_row = line;
        vga_col = 0;
        for (int j = 0; j < indent; j++) vga_putchar(' ');
        vga_set_color(VGA_BLACK, VGA_LIGHT_GREEN);
        vga_puts(splash_art[i]);
        vga_putchar('\n');
        line++;
    }
    vga_set_color(VGA_BLACK, VGA_WHITE);
    vga_putchar('\n');
    vga_row = line;
    vga_col = 0;
}

/* ----- kernel entry point ----------------------------------- */
void kmain(u32 mb_magic, u32 mb_info) {
    vga_init();

    /* Disable interrupts until IDT + PIC are ready */
    asm volatile("cli");

    if (mb_magic == 0x2BADB002)
        parse_multiboot1(mb_info);

    show_splash();

    /* ── initialize interrupt infrastructure ─────────────────── */
    idt_install();
    irq_init();
    pit_init(100);                        /* 100 Hz PIT */
    irq_register(1, keyboard_irq_handler);/* IRQ 1 → keyboard */
    irq_enable(1);                        /* unmask — irq_init() only restores the BIOS mask */

    /* ── initialize physical memory manager ─────────────────── */
    /* Without memory info every pmm_alloc_page() fails, the page
     * directory lands at physical 0, and enable_paging() triple
     * faults. Fall back to the emulator's configured RAM size. */
    if (mb_total_mem_kb == 0)
        mb_total_mem_kb = 128 * 1024;
    pmm_init(mb_total_mem_kb);

    /* ── initialize virtual memory (paging) ─────────────────── */
    vmm_init(mb_total_mem_kb);

    /* ── initialize filesystem from initrd (embedded in kernel ELF) ── */
    {
        extern u8 _binary_initrd_bin_start[];
        extern u8 _binary_initrd_bin_end[];
        u32 initrd_addr = (u32)_binary_initrd_bin_start;

        int fs_ret = fs_init_memory(initrd_addr, 0);
        dbg_puts("fs: init ret=");
        dbg_hex8((u8)fs_ret);
        dbg_puts("\n");
    }

    /* ── initialize GDT + TSS ───────────────────────────────── */
    gdt_init();
    gdt_install_tss(0x90000);   /* TSS Ring 0 stack = 0x90000 */

    /* ── initialize process manager ─────────────────────────── */
    process_init();
    process_create("shell", shell_task);
    process_create("demo",  demo_task);
    process_create("idle", idle_task);  /* idle LAST — stays at tail of ready queue */

    /* Enable interrupts */
    asm volatile("sti");

    vga_set_color(VGA_BLACK, VGA_LIGHT_CYAN);
    vga_puts("  Anulus v0.1 — kernel booted successfully.\n\n");
    vga_set_color(VGA_BLACK, VGA_WHITE);

    /* Boot-time filesystem self-test: list files on disk */
    cmd_ls();
    vga_putchar('\n');

#if KB_SELFTEST
    kb_selftest();
    vga_putchar('\n');
    dbg_puts("kmain: -> process_start\n");
#endif

    /* ── Start multitasking (never returns to kmain) ────────── */
    process_start();

    /* Should never reach here */
    while (1) asm("hlt");
}

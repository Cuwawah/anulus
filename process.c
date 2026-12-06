#include "process.h"
#include "pmm.h"
#include "vmm.h"
#include "gdt.h"

extern void process_entry(u32 *stack, void (*entry)(void));
extern void user_mode_entry(void);
extern u8 user_code[];
extern u32 user_code_size;

/* ── Process table ────────────────────────────────────────────── */
process_t procs[MAX_PROCS];
static process_t *current = 0;
static process_t *ready_head = 0;
static process_t *ready_tail = 0;
static u32 next_pid = 1;
u32 proc_count = 0;

/* Scheduler reentrancy guard (set around queue ops) */
volatile int sched_locked = 0;

/* ── Idle task: runs when nothing else is ready ───────────────── */
void idle_task(void) {
    while (1) {
        asm volatile("hlt");
        process_yield();  /* yield so other processes can run */
    }
}

/* ── Initialize process subsystem ─────────────────────────────── */
void process_init(void) {
    for (int i = 0; i < MAX_PROCS; i++) {
        procs[i].state = PROC_DONE;
        procs[i].pid = 0;
        procs[i].next = 0;
    }
    /* Idle task is created explicitly in kmain AFTER other tasks,
     * so it ends up at the tail of the ready queue. */
}

/* ── Create a new process ─────────────────────────────────────── */
u32 process_create(const char *name, void (*entry)(void)) {
    if (proc_count >= MAX_PROCS)
        return 0;

    /* Find free slot */
    process_t *proc = 0;
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i].state == PROC_DONE) {
            proc = &procs[i];
            break;
        }
    }
    if (!proc) return 0;

    /* Allocate kernel stack (1 page) */
    u32 stack_phys = pmm_alloc_page();
    if (!stack_phys) return 0;

    proc->pid = next_pid++;
    proc->state = PROC_READY;
    proc->kernel_stack = (u32 *)stack_phys;
    proc->page_dir = (u32 *)vmm_clone_pd();

    /* Identity-map the stack into the process's page directory */
    vmm_map_page_pd((u32)proc->page_dir, stack_phys, stack_phys, PAGE_PRESENT | PAGE_RW);
    proc->entry = entry;
    proc->user = 0;
    proc->ucode_phys = 0;
    proc->ustack_phys = 0;
    proc->heap_base = 0;
    proc->heap_brk = 0;

    /* Initialize FD table */
    for (int i = 0; i < MAX_FDS; i++) {
        proc->fd_table[i].in_use = 0;
        proc->fd_table[i].start_sector = 0;
        proc->fd_table[i].offset = 0;
        proc->fd_table[i].size_bytes = 0;
    }

    /* Copy name */
    char *d = proc->name;
    const char *s = name;
    while (*s && d < proc->name + 15)
        *d++ = *s++;
    *d = 0;

    /* Build initial stack frame (what context_switch pops):
     *
     *  Stack grows DOWN. sp starts at top of page.
     *  context_switch pops edi, esi, ebx, ebp then rets, so the frame
     *  must read EDI, ESI, EBX, EBP, entry_point at ascending addresses.
     *
     *  [entry_point]    ← return address for context_switch's `ret`
     *  [0]              ← EBP  (popped 4th)
     *  [0]              ← EBX  (popped 3rd)
     *  [0]              ← ESI  (popped 2nd)
     *  [0]              ← EDI  (popped 1st)
     *                     ↑ ESP points here (context_switch reads new_esp)
     */
    u32 *sp = (u32 *)(stack_phys + PAGE_SIZE);

    *--sp = (u32)entry;     /* return address (EIP) */
    *--sp = 0;              /* EBP */
    *--sp = 0;              /* EBX */
    *--sp = 0;              /* ESI */
    *--sp = 0;              /* EDI */

    proc->stack_ptr = sp;

    /* Add to ready queue */
    proc->next = 0;
    if (!ready_head) {
        ready_head = proc;
        ready_tail = proc;
    } else {
        ready_tail->next = proc;
        ready_tail = proc;
    }

    proc_count++;
    return proc->pid;
}

/* ── Create a ring 3 user process ───────────────────────────── */
u32 process_create_user(const char *name) {
    return process_create_user_blob(name, user_code, (u32)user_code_size);
}

u32 process_create_user_blob(const char *name, u8 *blob, u32 blob_size) {
    if (proc_count >= MAX_PROCS)
        return 0;

    /* Find free slot */
    process_t *proc = 0;
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i].state == PROC_DONE) {
            proc = &procs[i];
            break;
        }
    }
    if (!proc) return 0;

    /* Allocate kernel stack (1 page) */
    u32 kstack_phys = pmm_alloc_page();
    if (!kstack_phys) return 0;

    /* Allocate user code page (1 page) */
    u32 ucode_phys = pmm_alloc_page();
    if (!ucode_phys) { pmm_free_page(kstack_phys); return 0; }

    /* Allocate user stack page (1 page) */
    u32 ustack_phys = pmm_alloc_page();
    if (!ustack_phys) {
        pmm_free_page(kstack_phys);
        pmm_free_page(ucode_phys);
        return 0;
    }

    proc->pid = next_pid++;
    proc->state = PROC_READY;
    proc->kernel_stack = (u32 *)kstack_phys;
    proc->page_dir = (u32 *)vmm_clone_pd();
    proc->entry = user_mode_entry;
    proc->user = 1;
    proc->ucode_phys = ucode_phys;
    proc->ustack_phys = ustack_phys;
    proc->heap_base = ucode_phys + PAGE_SIZE;
    proc->heap_brk = proc->heap_base;

    /* Initialize FD table */
    for (int i = 0; i < MAX_FDS; i++) {
        proc->fd_table[i].in_use = 0;
        proc->fd_table[i].start_sector = 0;
        proc->fd_table[i].offset = 0;
        proc->fd_table[i].size_bytes = 0;
    }

    /* Identity-map kernel stack into process PD */
    vmm_map_page_pd((u32)proc->page_dir, kstack_phys, kstack_phys,
                     PAGE_PRESENT | PAGE_RW);

    /* Map user code page (ring 3 executable) */
    vmm_map_page_pd((u32)proc->page_dir, ucode_phys, ucode_phys,
                     PAGE_PRESENT | PAGE_USER);

    /* Map user stack page (ring 3 read/write) */
    vmm_map_page_pd((u32)proc->page_dir, ustack_phys, ustack_phys,
                     PAGE_PRESENT | PAGE_RW | PAGE_USER);

    /* Copy user blob into user code page */
    u8 *dst = (u8 *)ucode_phys;
    u32 code_size = blob_size;
    if (code_size > PAGE_SIZE) code_size = PAGE_SIZE;
    if (blob) {
        for (u32 i = 0; i < code_size; i++)
            dst[i] = blob[i];
    }

    /* Zero the rest of the page */
    for (u32 i = code_size; i < PAGE_SIZE; i++)
        dst[i] = 0;

    /* Copy name */
    char *d = proc->name;
    const char *s = name;
    while (*s && d < proc->name + 15)
        *d++ = *s++;
    *d = 0;

    /* Build kernel stack frame for first-time entry:
     *
     * Process_entry will ret to user_mode_entry, which does iret
     * into ring 3. The iret frame is at the bottom of the kernel stack.
     *
     * High addr (kstack + PAGE_SIZE)
     * ┌──────────────────────────┐
     * │  EBX = 0                │ ← context_switch pops these
     * │  ESI = 0                │
     * │  EDI = 0                │
     * │  EBP = 0                │
     * │  EIP = user_mode_entry  │ ← process_entry rets here
     * ├──────────────────────────┤
     * │  SS  = 0x23             │ ← IRET frame (user_mode_entry does iret)
     * │  ESP = ustack + PAGE    │
     * │  EFLAGS = 0x202 (IF=1) │
     * │  CS  = 0x1B             │
     * │  EIP = ucode_phys       │
     * └──────────────────────────┘
     * Low addr (kstack_phys)
     */
    u32 *sp = (u32 *)(kstack_phys + PAGE_SIZE);

    /* IRET frame (bottom of kernel stack) */
    *--sp = GDT_UDATA | 3;              /* SS: ring 3 data, RPL=3 */
    *--sp = ustack_phys + PAGE_SIZE;    /* ESP: top of user stack */
    *--sp = 0x00000202;                 /* EFLAGS: IF=1, reserved=0 */
    *--sp = GDT_UCODE | 3;             /* CS: ring 3 code, RPL=3 */
    *--sp = ucode_phys;                 /* EIP: user code entry */

    /* Return address for process_entry → user_mode_entry */
    *--sp = (u32)user_mode_entry;

    /* context_switch frame (callee-saved regs) */
    *--sp = 0;  /* EBP */
    *--sp = 0;  /* EDI */
    *--sp = 0;  /* ESI */
    *--sp = 0;  /* EBX */

    proc->stack_ptr = sp;

    /* Add to ready queue */
    proc->next = 0;
    if (!ready_head) {
        ready_head = proc;
        ready_tail = proc;
    } else {
        ready_tail->next = proc;
        ready_tail = proc;
    }

    proc_count++;
    return proc->pid;
}

/* ── Yield: voluntarily give up CPU ───────────────────────────── */
void process_yield(void) {
    if (!current || !ready_head)
        return;

    process_t *old = current;

    sched_locked = 1;

    /* If still runnable, put it at the back of the ready queue */
    if (old->state == PROC_RUNNING) {
        old->state = PROC_READY;
        old->next = 0;
        if (!ready_head) {
            ready_head = old;
            ready_tail = old;
        } else {
            ready_tail->next = old;
            ready_tail = old;
        }
    }

    /* Pick next from ready queue */
    process_t *next = ready_head;
    if (!next) {
        sched_locked = 0;
        return;
    }
    ready_head = next->next;
    if (!ready_head) ready_tail = 0;

    if (next == old) {
        old->state = PROC_RUNNING;
        sched_locked = 0;
        return;
    }

    next->state = PROC_RUNNING;
    current = next;

    /* Queue manipulation is done. A timer IRQ cannot nest another
     * process_yield here: process_yield only ever runs in ring 0, and
     * timer_irq defers when the interrupted CS is ring 0. */
    sched_locked = 0;

    /* context_switch writes old->stack_ptr before swapping stacks. It
     * must not be assigned from the return value: the resumed context
     * may be a process that has never run, in which case this frame is
     * never resumed and the yielder would keep a stale stack_ptr. */
    context_switch((u32)next->stack_ptr, (u32)next->page_dir,
                   (u32 *)&old->stack_ptr);
}

/* ── Exit: current process terminates itself ──────────────────── */
void process_exit(void) {
    if (!current) return;

    current->state = PROC_DONE;
    if (current->user) {
        if (current->ucode_phys) pmm_free_page(current->ucode_phys);
        if (current->ustack_phys) pmm_free_page(current->ustack_phys);
    }
    vmm_free_pd((u32)current->page_dir);
    pmm_free_page((u32)current->kernel_stack);
    proc_count--;

    process_yield();  /* schedule next; never returns if another process exists */
}

/* ── Kill: terminate any process by PID ───────────────────────── */
void process_kill(u32 pid) {
    if (pid == 0) return;

    /* If killing self, delegate to process_exit */
    if (current && current->pid == pid) {
        process_exit();
        return;
    }

    /* Search process table */
    for (int i = 0; i < MAX_PROCS; i++) {
        if (procs[i].pid == pid && procs[i].state != PROC_DONE) {
            /* Unlink from ready queue if parked there */
            if (procs[i].state == PROC_READY) {
                process_t *prev = 0;
                process_t *node = ready_head;
                while (node && node != &procs[i]) {
                    prev = node;
                    node = node->next;
                }
                if (node) {
                    if (prev)
                        prev->next = node->next;
                    else
                        ready_head = node->next;
                    if (ready_tail == node)
                        ready_tail = prev;
                }
            }
            procs[i].state = PROC_DONE;
            if (procs[i].user) {
                if (procs[i].ucode_phys) pmm_free_page(procs[i].ucode_phys);
                if (procs[i].ustack_phys) pmm_free_page(procs[i].ustack_phys);
            }
            vmm_free_pd((u32)procs[i].page_dir);
            pmm_free_page((u32)procs[i].kernel_stack);
            proc_count--;
            return;
        }
    }
}

/* ── Start first process (never returns) ──────────────────────── */
void process_start(void) {
    if (!ready_head)
        return;

    process_t *next = ready_head;
    ready_head = next->next;
    if (!ready_head) ready_tail = 0;

    next->state = PROC_RUNNING;
    current = next;

    /* Switch to first process's page tables, then enter via trampoline */
    load_cr3((u32)next->page_dir);
    process_entry(next->stack_ptr, next->entry);

    /* Never reaches here */
    while (1) asm("hlt");
}

/* ── Getters ──────────────────────────────────────────────────── */
u32 process_get_pid(void) {
    return current ? current->pid : 0;
}

u32 process_get_count(void) {
    return proc_count;
}

process_t *process_get_current(void) {
    return current;
}

/* ── File descriptor helpers ────────────────────────────────────── */

/* Allocate a free fd slot. Returns fd index (0..MAX_FDS-1) or -1. */
int process_fd_alloc(void) {
    if (!current) return -1;
    for (int i = 0; i < MAX_FDS; i++) {
        if (!current->fd_table[i].in_use) {
            current->fd_table[i].in_use = 1;
            current->fd_table[i].start_sector = 0;
            current->fd_table[i].offset = 0;
            current->fd_table[i].size_bytes = 0;
            return i;
        }
    }
    return -1;
}

void process_fd_free(int fd) {
    if (!current) return;
    if (fd < 0 || fd >= MAX_FDS) return;
    current->fd_table[fd].in_use = 0;
    current->fd_table[fd].start_sector = 0;
    current->fd_table[fd].offset = 0;
    current->fd_table[fd].size_bytes = 0;
}

fd_entry_t *process_fd_get(int fd) {
    if (!current) return 0;
    if (fd < 0 || fd >= MAX_FDS) return 0;
    if (!current->fd_table[fd].in_use) return 0;
    return &current->fd_table[fd];
}

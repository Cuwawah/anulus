#ifndef PROCESS_H
#define PROCESS_H

#include "idt.h"

/* ── Process states ───────────────────────────────────────────── */
#define PROC_CREATED    0
#define PROC_READY      1
#define PROC_RUNNING    2
#define PROC_BLOCKED    3
#define PROC_DONE       4

#define MAX_PROCS       16
#define PROC_STACK_SIZE 4096   /* 4 KB kernel stack per process */
#define MAX_FDS         8      /* max open files per process */

/* ── File descriptor entry ──────────────────────────────────────── */
typedef struct {
    int     in_use;      /* 1 if this fd slot is open */
    u32     start_sector;/* file start sector on disk */
    u32     offset;      /* current read offset (bytes) */
    u32     size_bytes;  /* total file size in bytes */
} fd_entry_t;

/* ── Task Control Block ───────────────────────────────────────── */
typedef struct process {
    u32 pid;
    u32 state;
    u32 *stack_ptr;        /* saved ESP (points into kernel_stack) */
    u32 *page_dir;         /* physical address of page directory (CR3) */
    void (*entry)(void);   /* process entry function */
    char name[16];
    u32 *kernel_stack;     /* base of kernel stack (page-aligned) */
    u32 user;              /* 0 = kernel process, 1 = ring 3 user process */
    u32 ucode_phys;        /* physical address of user code page (0 if kernel) */
    u32 ustack_phys;       /* physical address of user stack page (0 if kernel) */
    u32 heap_base;         /* start of heap (rounded up after code+stack) */
    u32 heap_brk;          /* current heap break */
    struct process *next;  /* linked list for scheduler */
    fd_entry_t fd_table[MAX_FDS]; /* open file descriptors */
} process_t;

/* ── API ──────────────────────────────────────────────────────── */
void process_init(void);
u32  process_create(const char *name, void (*entry)(void));
u32  process_create_user(const char *name);
u32  process_create_user_blob(const char *name, u8 *blob, u32 blob_size);
void process_yield(void);
void process_exit(void);
void process_kill(u32 pid);
void process_start(void);
u32  process_get_pid(void);
u32  process_get_count(void);
process_t *process_get_current(void);

/* ── File descriptor helpers ────────────────────────────────────── */
int  process_fd_alloc(void);
void process_fd_free(int fd);
fd_entry_t *process_fd_get(int fd);

/* ── Built-in tasks ───────────────────────────────────────────── */
void idle_task(void);

/* Process table access (for ps command) */
extern process_t procs[];
extern u32 proc_count;

/* Scheduler reentrancy guard — timer preemption skips while set */
extern volatile int sched_locked;

/* ── Assembly: context switch + first-time entry ──────────────── */
/* old_esp_out receives the yielder's saved ESP before the stacks are
 * swapped — see context_switch.s. */
void context_switch(u32 new_esp, u32 new_cr3, u32 *old_esp_out);
void process_entry(u32 *stack, void (*entry)(void));

#endif

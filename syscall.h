#ifndef SYSCALL_H
#define SYSCALL_H

#include "idt.h"

/* ── Syscall numbers ─────────────────────────────────────────── */
#define SYS_EXIT         0
#define SYS_GETPID       1
#define SYS_WRITE        2
#define SYS_READ         3
#define SYS_YIELD        4
#define SYS_SLEEP        5
#define SYS_GET_TICKS    6
#define SYS_PS           7
#define SYS_KILL         8
#define SYS_PUTCHAR      9
#define SYS_GETCHAR      10
#define SYS_MALLOC       11
#define SYS_FREE         12
#define SYS_GET_PAGE_SIZE 13
#define SYS_SBRK         14
#define SYS_OPEN         15
#define SYS_CLOSE        16
#define SYS_EXEC         17
#define SYSCALL_MAX      18

/* ── Syscall handler (called from INT 0x80) ──────────────────── */
void syscall_handler(registers_t *regs);

#endif

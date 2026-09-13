#ifndef PIT_H
#define PIT_H

typedef unsigned int u32;

void pit_init(u32 freq_hz);
u32  pit_get_ticks(void);
void pit_sleep(u32 ms);

/* Set when a quantum expires while in ring 0 — drained on syscall exit */
extern volatile int need_resched;

/* Preemption time slice in timer ticks */
#define PREEMPT_QUANTUM 5

#endif

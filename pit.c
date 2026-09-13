#include "pit.h"
#include "irq.h"
#include "process.h"

static inline void outb(u16 port, u8 val) {
    asm volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static volatile u32 timer_ticks = 0;
static u32 timer_freq = 100;
volatile int need_resched = 0;
static u32 slice_used = 0;

static void timer_irq(registers_t *regs) {
    timer_ticks++;

    /* Preemptive time slicing */
    if (++slice_used < PREEMPT_QUANTUM)
        return;
    slice_used = 0;

    /* Never interrupt the scheduler itself */
    if (sched_locked) {
        need_resched = 1;
        return;
    }

    process_t *cur = process_get_current();
    if (!cur || cur->state != PROC_RUNNING)
        return;

    if ((regs->cs & 3) == 3) {
        /* Interrupted user code — kernel state is clean, preempt now.
         * Resume path: timer_irq tail → EOI → iret. */
        process_yield();
    } else {
        /* Interrupted ring 0 — defer to syscall exit / next yield */
        need_resched = 1;
    }
}

void pit_init(u32 freq_hz) {
    timer_freq = freq_hz;

    /* Register timer IRQ handler (IRQ 0 → INT 32) */
    irq_register(0, timer_irq);

    /* PIT base frequency: 1,193,182 Hz */
    u32 divisor = 1193182 / freq_hz;

    /* Channel 0, lo/hi byte, Mode 3 (square wave) */
    outb(0x43, 0x36);
    outb(0x40, divisor & 0xFF);
    outb(0x40, (divisor >> 8) & 0xFF);

    /* Enable IRQ 0 on PIC */
    irq_enable(0);
}

u32 pit_get_ticks(void) {
    return timer_ticks;
}

void pit_sleep(u32 ms) {
    u32 target = timer_ticks + (ms * timer_freq + 999) / 1000;
    if (target == timer_ticks) target = timer_ticks + 1;
    while (timer_ticks < target) {
        asm volatile("hlt");
        process_yield();
    }
}

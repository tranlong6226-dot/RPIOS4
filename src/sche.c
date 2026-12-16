#include "irq.h"
#include "printf.h"
#include "sche.h"
#include "mm.h"
#include "timer.h"
#include "dma.h"
#include "panic.h"

static struct task_struct init_task = INIT_TASK;
struct task_struct *current = &(init_task);
struct task_struct *task[NR_TASKS] = { &(init_task), };
int nr_tasks = 1;

void preempt_disable(void) {
    current->preempt_count++;
}

void preempt_enable(void) {
    if (current->preempt_count <= 0) panic("Unbalanced preempt_enable");
    current->preempt_count--;
}

static void reap_zombies(void)
{
    /* Called on the next task's stack, with IRQ masked. */
    for (int i = 1; i < NR_TASKS; i++) {
        struct task_struct *p = task[i];
        if (p && p != current && p->state == TASK_ZOMBIE && !dma_task_busy(p) && !p->sync_refs) {
            task[i] = 0;
            destroy_address_space(p);
            if (memory_free_owned((unsigned long)p, p->page_generation, p)) panic("Stale PCB");
        }
    }
}

void _schedule(void) {
    unsigned long flags = irq_save();
    preempt_disable();
    int next, c;
    struct task_struct *p;
    while (1) {
        c = -1;
        next = 0;
        for (int i = 0; i < NR_TASKS; i++) {
            p = task[i];
            if (p && p->state == TASK_RUNNING && p->counter > c) {
                c = p->counter;
                next = i;
            }
        }
        if (c) {
            break;
        }
        for (int i = 0; i < NR_TASKS; i++) {
            p = task[i];
            if (p) {
                p->counter = (p->counter >> 1) + p->priority;
            }
        }
    }
    
    switch_to(task[next]);
    reap_zombies();
    preempt_enable();
    irq_restore(flags);
}

void schedule(void) {
    current->counter = 0;
    _schedule();
}

void switch_to(struct task_struct *next) {
    if (current == next)
        return;
    task_stack_check(current);
    task_stack_check(next);
    struct task_struct *prev = current;
    unsigned long now = timer_get_ticks();
    prev->cpu_time_us += now - prev->run_start_us;
    next->run_start_us = now;
    current = next;
    set_pgd(next->mm.pgd);
    cpu_switch_to(prev, next);
}

void schedule_tail(void) {
    reap_zombies();
    preempt_enable();
}

void timer_tick(void)
{
    unsigned long now = timer_get_uptime_ms();
    for (int i = 0; i < NR_TASKS; i++) {
        struct task_struct *p = task[i];
        if (p && p->state == TASK_SLEEPING && p->wake_time_ms != ~0UL && now >= p->wake_time_ms) {
            p->state = TASK_RUNNING;
            p->wake_time_ms = 0;
        }
    }

    --current->counter;
    if (current->counter > 0 || current->preempt_count > 0) {
        return;
    }
    current->counter = 0;
    _schedule();
}

void exit_process(void) {
    irq_disable();
    if (current->sync_refs || dma_task_busy(current)) panic("Exit while holding resource");
    current->state = TASK_ZOMBIE;
    schedule();
    /* A zombie must never run again. */
    for (;;) asm volatile("wfe");
}

void print_task_info(void) {
    struct row {
        int state, counter, priority;
        unsigned short stack;
        unsigned char pid, pages;
    } rows[NR_TASKS];
    _Static_assert(sizeof(rows) <= 1024, "Task snapshot exceeds stack budget");
    unsigned long flags = irq_save();
    int n = 0;
    for (int i = 0; i < NR_TASKS; i++) if (task[i]) {
        struct task_struct *p = task[i];
        rows[n++] = (struct row){.pid = (unsigned char)i, .state = (int)p->state,
            .counter = (int)p->counter, .priority = (int)p->priority,
            .pages = (unsigned char)p->mm.user_pages_count, .stack = (unsigned short)task_stack_used(p)};
    }
    irq_restore(flags);
    const char *states[] = {"RUNNABLE", "ZOMBIE", "SLEEPING", "STOPPED"};
    printf("PID | STATE | COUNTER | PRIO | USER_PAGES | STACK_USED(test)\n");
    for (int i = 0; i < n; i++) printf("%d | %s | %d | %d | %d | %d\n", rows[i].pid,
        rows[i].state >= 0 && rows[i].state < 4 ? states[rows[i].state] : "INVALID",
        rows[i].counter, rows[i].priority, rows[i].pages, rows[i].stack);
}

int kill_process(int pid) {
    if (pid <= 1 || pid >= NR_TASKS) return -1;
    unsigned long flags = irq_save();
    struct task_struct *p = task[pid];
    if (!p || p->state == TASK_ZOMBIE || dma_task_busy(p) || p->sync_refs || (p->flags & PF_KTHREAD)) {
        irq_restore(flags);
        return -1;
    }
    if (p == current) exit_process();
    p->state = TASK_ZOMBIE;
    reap_zombies();
    irq_restore(flags);
    return 0;
}

void sleep_process(unsigned long ms)
{
    if (ms == 0) return;
    unsigned long flags = irq_save();
    unsigned long now = timer_get_uptime_ms();
    if (ms >= ~0UL - now) ms = ~0UL - now - 1;
    current->wake_time_ms = now + ms;
    current->state = TASK_SLEEPING;
    schedule();
    irq_restore(flags);
}

int stop_process(int pid)
{
    if (pid <= 1 || pid >= NR_TASKS) return -1; // Bảo vệ PID 0 và Shell PID 1
    preempt_disable();
    struct task_struct *p = task[pid];
    if (!p || p == current || p->state != TASK_RUNNING || dma_task_busy(p) || p->sync_refs || (p->flags & PF_KTHREAD)) {
        preempt_enable();
        return -1;
    }
    p->state = TASK_STOPPED;
    preempt_enable();
    return 0;
}

int cont_process(int pid)
{
    if (pid <= 1 || pid >= NR_TASKS) return -1;
    preempt_disable();
    struct task_struct *p = task[pid];
    if (!p || p->state != TASK_STOPPED) {
        preempt_enable();
        return -1;
    }
    p->wake_time_ms = 0;
    p->state = TASK_RUNNING;
    preempt_enable();
    return 0;
}
#define STACK_GUARD 0x535441434b474152UL
void task_stack_init(struct task_struct *p) {
    p->stack_guard = STACK_GUARD;
#ifdef RPIOS_TEST
    unsigned char *begin = (unsigned char *)(p + 1);
    unsigned char *end = (unsigned char *)p + THREAD_SIZE - 272;
    while (begin < end) *begin++ = 0xa5;
#endif
}
void task_stack_check(struct task_struct *p) {
    extern unsigned long boot_stack_bottom;
    if (p == task[0]) {
        if (boot_stack_bottom != STACK_GUARD) panic("Boot stack canary corrupted");
    } else if (p->stack_guard != STACK_GUARD) panic("Kernel stack canary corrupted");
}
unsigned long task_stack_used(struct task_struct *p) {
#ifdef RPIOS_TEST
    if (p == task[0]) return 0;
    unsigned char *cursor = (unsigned char *)(p + 1);
    unsigned char *end = (unsigned char *)p + THREAD_SIZE - 272;
    while (cursor < end && *cursor == 0xa5) cursor++;
    return (unsigned long)(end - cursor);
#else
    (void)p;
    return 0;
#endif
}
unsigned long task_cpu_time_us(void) {
    unsigned long flags = irq_save();
    unsigned long result = current->cpu_time_us + timer_get_ticks() - current->run_start_us;
    irq_restore(flags);
    return result;
}

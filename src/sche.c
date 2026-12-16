#include "irq.h"
#include "printf.h"
#include "sche.h"
#include "mm.h"
#include "timer.h"

static struct task_struct init_task = INIT_TASK;
struct task_struct *current = &(init_task);
struct task_struct *task[NR_TASKS] = { &(init_task), };
int nr_tasks = 1;

void preempt_disable(void) {
    current->preempt_count++;
}

void preempt_enable(void) {
    current->preempt_count--;
}

void _schedule(void) {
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
    preempt_enable();
}

void schedule(void) {
    current->counter = 0;
    _schedule();
}

void switch_to(struct task_struct *next) {
    if (current == next)
        return;
    struct task_struct *prev = current;
    current = next;
    set_pgd(next->mm.pgd);
    cpu_switch_to(prev, next);
}

void schedule_tail(void) {
    preempt_enable();
}

void timer_tick(void)
{
    unsigned long now = timer_get_uptime_ms();
    for (int i = 0; i < NR_TASKS; i++) {
        struct task_struct *p = task[i];
        if (p && p->state == TASK_SLEEPING && now >= p->wake_time_ms) {
            p->state = TASK_RUNNING;
            p->wake_time_ms = 0;
        }
    }

    --current->counter;
    if (current->counter > 0 || current->preempt_count > 0) {
        return;
    }
    current->counter = 0;
    irq_enable();
    _schedule();
    irq_disable();
}

void exit_process() {
    preempt_disable();
    for (int i = 0; i < NR_TASKS; i++) {
        if (task[i] == current) {
            task[i]->state = TASK_ZOMBIE;
            break;
        }
    }
    for (int i = 0; i < current->mm.user_pages_count; i++) {
        free_page(current->mm.user_pages[i].phys_addr);
    }
    for (int i = 0; i < current->mm.kernel_pages_count; i++) {
        free_page(current->mm.kernel_pages[i]);
    }
    current->mm.user_pages_count = 0;
    current->mm.kernel_pages_count = 0;
    current->mm.pgd = 0;

    preempt_enable();
    schedule();
}

void print_task_info(void) {
    printf("PID | STATE    | COUNTER | PRIO | USER_PAGES\n");
    printf("----+----------+---------+------+-----------\n");
    for (int i = 0; i < NR_TASKS; i++) {
        if (task[i] == 0) continue;

        const char *st;
        if (task[i]->state == TASK_RUNNING) {
            st = (task[i] == current) ? "\033[1;32mRUNNING \033[0m"
                                      : "\033[1;36mREADY   \033[0m";
        } else if (task[i]->state == TASK_SLEEPING) {
            st = "\033[1;33mSLEEPING\033[0m";
        } else if (task[i]->state == TASK_STOPPED) {
            st = "\033[1;35mSTOPPED \033[0m";
        } else {
            st = "\033[2;31mZOMBIE  \033[0m";
        }

        printf(" %d  | %s |    %d    |  %d   |     %d\n",
               i, st, (int)task[i]->counter, (int)task[i]->priority,
               task[i]->mm.user_pages_count);
    }
}

int kill_process(int pid) {
    // Bảo vệ PID 0 (kernel idle) và PID 1 (Mini Shell)
    if (pid <= 1 || pid >= NR_TASKS) {
        return -1;
    }

    preempt_disable();
    struct task_struct *p = task[pid];
    if (p == 0 || p->state == TASK_ZOMBIE) {
        preempt_enable();
        return -1;
    }

    p->state = TASK_ZOMBIE;
    // Giải phóng các trang RAM của tiến trình bị kill
    for (int i = 0; i < p->mm.kernel_pages_count; i++) {
        free_page(p->mm.kernel_pages[i]);
    }
    p->mm.kernel_pages_count = 0;
    for (int i = 0; i < p->mm.user_pages_count; i++) {
        free_page(p->mm.user_pages[i].phys_addr);
    }
    p->mm.user_pages_count = 0;

    preempt_enable();
    return 0;
}

void sleep_process(unsigned long ms)
{
    if (ms == 0) return;
    preempt_disable();
    current->wake_time_ms = timer_get_uptime_ms() + ms;
    current->state = TASK_SLEEPING;
    preempt_enable();
    schedule();
}

int stop_process(int pid)
{
    if (pid <= 1 || pid >= NR_TASKS) return -1; // Bảo vệ PID 0 và Shell PID 1
    preempt_disable();
    struct task_struct *p = task[pid];
    if (!p || (p->state != TASK_RUNNING && p->state != TASK_SLEEPING)) {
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
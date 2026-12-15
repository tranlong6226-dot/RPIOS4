#include "mm.h"
#include "sche.h"
#include "fork.h"
#include "entry.h"
#include "utils.h"

int copy_process(unsigned long clone_flags, unsigned long fn, unsigned long arg, unsigned long stack) {
    preempt_disable();

    // 1. Tìm slot trống hoặc tái sử dụng slot ZOMBIE cũ
    int pid = -1;
    for (int i = 1; i < NR_TASKS; i++) {
        if (task[i] == 0) {
            pid = i;
            break;
        }
        if (task[i]->state == TASK_ZOMBIE && task[i] != current) {
            // Thu hồi trang kernel stack / task_struct của tiến trình đã chết
            free_page((unsigned long)task[i] - VA_START);
            task[i] = 0;
            pid = i;
            break;
        }
    }
    if (pid < 0) {
        preempt_enable();
        return -1;
    }

    // 2. Cấp phát trang task_struct mới
    struct task_struct *p = (struct task_struct *)allocate_kernel_page();
    if (!p) {
        preempt_enable();
        return -1;
    }

    struct pt_regs *childregs = task_pt_regs(p);
    memzero((unsigned long)childregs, sizeof(struct pt_regs));
    memzero((unsigned long)&p->cpu_context, sizeof(struct cpu_context));

    if (clone_flags & PF_KTHREAD) {
        p->cpu_context.x19 = fn;
        p->cpu_context.x20 = arg;
    } else {
        struct pt_regs *cur_regs = task_pt_regs(current);
        *childregs = *cur_regs;
        childregs->regs[0] = 0;
        if (copy_virt_memory(p) < 0) {
            free_page((unsigned long)p - VA_START);
            preempt_enable();
            return -1;
        }
    }

    p->flags = clone_flags;
    p->priority = current->priority;
    p->state = TASK_RUNNING;
    p->wake_time_ms = 0;
    p->counter = p->priority;
    p->preempt_count = 1;

    p->cpu_context.pc = (unsigned long)ret_from_fork;
    p->cpu_context.sp = (unsigned long)childregs;

    task[pid] = p;
    if (pid >= nr_tasks) {
        nr_tasks = pid + 1;
    }

    preempt_enable();
    return pid;
}

struct pt_regs *task_pt_regs(struct task_struct *tsk) {
    unsigned long p = (unsigned long)tsk + THREAD_SIZE - sizeof(struct pt_regs);
    return (struct pt_regs *)p;
}

int move_to_user_mode(unsigned long start, unsigned long size, unsigned long pc)
{
    struct pt_regs *regs = task_pt_regs(current);
    memzero((unsigned long)regs, sizeof(*regs));
    regs->pstate = PSR_MODE_EL0t;
    regs->pc = pc;

    unsigned long offset = 0;
    while (offset < size) {
        unsigned long code_page = allocate_user_page(current, offset);
        if (code_page == 0) {
            return -1;
        }
        unsigned long chunk = size - offset;
        if (chunk > PAGE_SIZE) {
            chunk = PAGE_SIZE;
        }
        memcpy((void *)code_page, (void *)(start + offset), chunk);
        offset += PAGE_SIZE;
    }

    // Đặt Stack cách vùng code 1 trang đệm để không đè lên code/rodata
    regs->sp = offset + 2 * PAGE_SIZE;

    set_pgd(current->mm.pgd);
    return 0;
}
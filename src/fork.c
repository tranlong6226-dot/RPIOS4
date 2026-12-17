#include "mm.h"
#include "sche.h"
#include "fork.h"
#include "entry.h"
#include "utils.h"
#include "mmu.h"
#include "irq.h"

_Static_assert(sizeof(struct pt_regs) == S_FRAME_SIZE, "Trap frame ABI changed");
_Static_assert(__builtin_offsetof(struct task_struct, cpu_context) == THREAD_CPU_CONTEXT, "Context ABI changed");
_Static_assert(sizeof(struct task_struct) + S_FRAME_SIZE + 2048 <= THREAD_SIZE, "Kernel stack budget too small");

int copy_process(unsigned long clone_flags, unsigned long fn, unsigned long arg, unsigned long stack) {
    (void)stack;
    preempt_disable();

    /* Reaper owns zombie cleanup; fork only uses NULL slots. */
    int pid = -1;
    for (int i = 1; i < NR_TASKS; i++) {
        if (task[i] == 0) {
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
            destroy_address_space(p);
            free_page((unsigned long)p - VA_START);
            preempt_enable();
            return -1;
        }
    }

    task_stack_init(p);
    p->page_generation = memory_page_generation((unsigned long)p);
    memory_set_owner((unsigned long)p, p);
    p->flags = clone_flags;
    p->priority = current->priority;
    p->state = TASK_RUNNING;
    p->wake_time_ms = 0;
    p->sleep_reason = SLEEP_NONE;
    p->remaining_sleep_ms = 0;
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

    extern char user_begin[], user_ro_begin[], user_rw_begin[], user_file_end[];
    unsigned long file_size = (unsigned long)user_file_end - (unsigned long)user_begin;
    unsigned long ro = (unsigned long)user_ro_begin - (unsigned long)user_begin;
    unsigned long rw = (unsigned long)user_rw_begin - (unsigned long)user_begin;
    unsigned long offset = 0;
    while (offset < size) {
        unsigned long permissions = offset < ro ? USER_RX : offset < rw ? USER_RO : USER_RW;
        unsigned long code_page = allocate_user_page_flags(current, offset, permissions);
        if (code_page == 0) {
            return -1;
        }
        unsigned long chunk = offset < file_size ? file_size - offset : 0;
        if (chunk > PAGE_SIZE) {
            chunk = PAGE_SIZE;
        }
        memcpy((void *)code_page, (void *)(start + offset), chunk);
        offset += PAGE_SIZE;
    }

    // Đặt Stack cách vùng code 1 trang đệm để không đè lên code/rodata
    current->mm.stack_start = offset + PAGE_SIZE;
    current->mm.stack_end = offset + 2 * PAGE_SIZE;
    regs->sp = current->mm.stack_end;

    current->flags &= ~PF_KTHREAD;
    set_pgd(current->mm.pgd);
    return 0;
}
/* Both workers are published before either can run. */
int copy_kernel_pair(unsigned long fn1, unsigned long arg1, unsigned long fn2, unsigned long arg2) {
    preempt_disable();
    int a = copy_process(PF_KTHREAD, fn1, arg1, 0);
    int b = a < 0 ? -1 : copy_process(PF_KTHREAD, fn2, arg2, 0);
    if (a >= 0 && b < 0) {
        unsigned long flags = irq_save();
        struct task_struct *p = task[a];
        task[a] = 0;
        free_page((unsigned long)p);
        irq_restore(flags);
    }
    preempt_enable();
    return b < 0 ? -1 : 0;
}

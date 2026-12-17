    #pragma once

    #define THREAD_CPU_CONTEXT  0   // offset của cpu_context trong task_struct

    #ifndef __ASSEMBLER__

    #define THREAD_SIZE         4096
    #define NR_TASKS            64

    #define FIRST_TASK          task[0]
    #define LAST_TASK           task[NR_TASKS - 1]

    #define TASK_RUNNING        0
    #define TASK_ZOMBIE         1
    #define TASK_SLEEPING       2
    #define TASK_STOPPED        3



    #define PF_KTHREAD          0x00000002

    #define MAX_PROCESS_PAGES 16



    extern struct task_struct *current;
    extern struct task_struct *task[NR_TASKS];
    extern int nr_tasks;

    enum task_sleep_reason {
        SLEEP_NONE  = 0,
        SLEEP_TIMER = 1,   // Ngủ do gọi sys_sleep() -> ĐƯỢC PHÉP stop/cont
        SLEEP_SYNC  = 2,   // Ngủ trong hàng đợi Mutex/Semaphore -> CẤM stop
        SLEEP_DMA   = 3,   // Ngủ chờ ngắt DMA IRQ 21 -> CẤM stop
        SLEEP_IO    = 4    // Ngủ chờ phím UART RX (dùng ở Phần 1B) -> CẤM stop
    };

    struct cpu_context {
        unsigned long x19;
        unsigned long x20;
        unsigned long x21;
        unsigned long x22;
        unsigned long x23;
        unsigned long x24;
        unsigned long x25;
        unsigned long x26;
        unsigned long x27;
        unsigned long x28;
        unsigned long fp;
        unsigned long sp;
        unsigned long pc;
    };

    struct user_page {
        unsigned long phys_addr;
        unsigned long virt_addr;
        unsigned long permissions;
        unsigned int generation;
    };

    struct mm_struct {
        unsigned long pgd;
        int user_pages_count;
        struct user_page user_pages[MAX_PROCESS_PAGES];
        int kernel_pages_count;
        unsigned long kernel_pages[MAX_PROCESS_PAGES];
        unsigned int kernel_generations[MAX_PROCESS_PAGES];
        unsigned long stack_start, stack_end;
    };

    struct task_struct {
        struct cpu_context cpu_context;
        long state;
        long counter;
        long priority;
        long preempt_count;    
        unsigned long flags;
        struct mm_struct mm;
        unsigned long wake_time_ms;
        unsigned long cpu_time_us, run_start_us;
        unsigned long stack_guard;
        unsigned int page_generation;
        unsigned int sync_refs;
        unsigned int wait_granted;
        int sleep_reason;
        unsigned long remaining_sleep_ms;
        
    };

    extern void sched_init(void);
    extern void schedule(void);
    extern void timer_tick(void);
    extern void preempt_disable(void);
    extern void preempt_enable(void);
    extern void switch_to(struct task_struct *next);
    extern void cpu_switch_to(struct task_struct *prev, struct task_struct *next);
    extern void schedule_tail(void);
    extern void exit_process(void);


    void sleep_process(unsigned long ms);
    int stop_process(int pid);
    int cont_process(int pid);

    void print_task_info(void);

    int kill_process(int pid);
    unsigned long task_cpu_time_us(void);
    void task_stack_init(struct task_struct *p);
    void task_stack_check(struct task_struct *p);
    unsigned long task_stack_used(struct task_struct *p);

    #define INIT_TASK \
    { .priority = 1, .flags = PF_KTHREAD }
    #endif

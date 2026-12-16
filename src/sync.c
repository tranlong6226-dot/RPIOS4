#include "sync.h"
#include "fork.h"
#include "irq.h"
#include "sche.h"
#include "printf.h"

// ======================== BLOCKING MUTEX ========================

void mutex_init(mutex_t *m) {
    m->locked = 0;
    m->owner = 0;
    m->head = 0;
    m->tail = 0;
    m->guard.lock = 0;
}

void mutex_lock(mutex_t *m) {
    while (1) {
        irq_disable();
        spin_lock_raw(&m->guard.lock);

        if (!m->locked) {
            m->locked = 1;
            m->owner = current;
            spin_unlock_raw(&m->guard.lock);
            irq_enable();
            return;
        }

        // Khóa đang bận -> đưa vào hàng đợi FIFO và chuyển sang TASK_SLEEPING
        int next_tail = (m->tail + 1) % SYNC_MAX_WAITERS;
        if (next_tail != m->head) {
            m->waiters[m->tail] = current;
            m->tail = next_tail;
        }
        current->wake_time_ms = ~0ULL;   // Không để timer_tick đánh thức nhầm
        current->state = TASK_SLEEPING;

        spin_unlock_raw(&m->guard.lock);
        irq_enable();

        schedule();
    }
}

void mutex_unlock(mutex_t *m) {
    irq_disable();
    spin_lock_raw(&m->guard.lock);

    m->locked = 0;
    m->owner = 0;

    if (m->head != m->tail) {
        struct task_struct *t = m->waiters[m->head];
        m->head = (m->head + 1) % SYNC_MAX_WAITERS;
        if (t && t->state == TASK_SLEEPING) {
            t->state = TASK_RUNNING;
        }
    }

    spin_unlock_raw(&m->guard.lock);
    irq_enable();
}

// ====================== COUNTING SEMAPHORE ======================

void sem_init(semaphore_t *s, int initial_count) {
    s->count = initial_count;
    s->head = 0;
    s->tail = 0;
    s->guard.lock = 0;
}

void sem_wait(semaphore_t *s) {
    while (1) {
        irq_disable();
        spin_lock_raw(&s->guard.lock);

        if (s->count > 0) {
            s->count--;
            spin_unlock_raw(&s->guard.lock);
            irq_enable();
            return;
        }

        int next_tail = (s->tail + 1) % SYNC_MAX_WAITERS;
        if (next_tail != s->head) {
            s->waiters[s->tail] = current;
            s->tail = next_tail;
        }
        current->wake_time_ms = ~0ULL;
        current->state = TASK_SLEEPING;

        spin_unlock_raw(&s->guard.lock);
        irq_enable();

        schedule();
    }
}

void sem_signal(semaphore_t *s) {
    irq_disable();
    spin_lock_raw(&s->guard.lock);

    s->count++;
    if (s->head != s->tail) {
        struct task_struct *t = s->waiters[s->head];
        s->head = (s->head + 1) % SYNC_MAX_WAITERS;
        if (t && t->state == TASK_SLEEPING) {
            t->state = TASK_RUNNING;
        }
    }

    spin_unlock_raw(&s->guard.lock);
    irq_enable();
}

// ================ DEMO 1: RACE CONDITION VS MUTEX ================

#define SYNC_ITERS 100

static volatile int shared_counter = 0;
static volatile int use_mutex_mode = 0;
static mutex_t test_mutex;
static semaphore_t sync_done_sem;

static void sync_worker(unsigned long id) {
    for (int i = 0; i < SYNC_ITERS; i++) {
        if (use_mutex_mode) {
            mutex_lock(&test_mutex);
        }

        // Tách Read - Schedule - Write để mô phỏng bị ngắt cắt ngang giữa vùng găng
        int tmp = shared_counter;
        schedule();
        shared_counter = tmp + 1;

        if (use_mutex_mode) {
            mutex_unlock(&test_mutex);
        }
    }

    sem_signal(&sync_done_sem);
    exit_process();
}

void sync_run_test(void) {
    int expected = SYNC_ITERS * 2;
    mutex_init(&test_mutex);

    printf("\033[1;36m[SYNC]\033[0m Testing 2 concurrent workers (%d increments each, expected = %d)...\n",
           SYNC_ITERS, expected);

    // --- Lượt 1: Không dùng khóa (Lộ Race Condition) ---
    shared_counter = 0;
    use_mutex_mode = 0;
    sem_init(&sync_done_sem, 0);

    copy_process(PF_KTHREAD, (unsigned long)&sync_worker, 1, 0);
    copy_process(PF_KTHREAD, (unsigned long)&sync_worker, 2, 0);

    sem_wait(&sync_done_sem);
    sem_wait(&sync_done_sem);

    printf("  1. Without Lock : counter = \033[1;31m%d\033[0m / %d (Race Condition! Lost %d updates)\n",
           shared_counter, expected, expected - shared_counter);

    // --- Lượt 2: Bật Blocking Mutex (An toàn tuyệt đối) ---
    shared_counter = 0;
    use_mutex_mode = 1;
    sem_init(&sync_done_sem, 0);

    copy_process(PF_KTHREAD, (unsigned long)&sync_worker, 1, 0);
    copy_process(PF_KTHREAD, (unsigned long)&sync_worker, 2, 0);

    sem_wait(&sync_done_sem);
    sem_wait(&sync_done_sem);

    if (shared_counter == expected) {
        printf("  2. With Mutex   : counter = \033[1;32m%d\033[0m / %d (\033[1;32mPASS\033[0m - Blocking Mutex + dmb sy)\n",
       shared_counter, expected);
    } else {
        printf("  2. With Mutex   : counter = \033[1;31m%d\033[0m / %d (FAIL)\n",
               shared_counter, expected);
    }
}

// ========== DEMO 2: PRODUCER - CONSUMER (BOUNDED BUFFER) ==========

#define PC_BUF_SIZE  4
#define PC_ITEMS     10

static int pc_buf[PC_BUF_SIZE];
static int pc_in = 0;
static int pc_out = 0;
static int pc_sum_produced = 0;
static int pc_sum_consumed = 0;

static mutex_t pc_mutex;
static semaphore_t pc_empty;
static semaphore_t pc_full;
static semaphore_t pc_done_sem;

static void producer_worker(unsigned long arg) {
    (void)arg;
    for (int i = 1; i <= PC_ITEMS; i++) {
        int item = i * 10;

        sem_wait(&pc_empty);          // Ngủ nếu bộ đệm đầy (empty == 0)
        mutex_lock(&pc_mutex);        // Khóa vùng găng bộ đệm

        pc_buf[pc_in] = item;
        printf("  \033[1;32m[Producer]\033[0m Put  %d -> slot[%d]\n", item, pc_in);
        pc_in = (pc_in + 1) % PC_BUF_SIZE;
        pc_sum_produced += item;

        mutex_unlock(&pc_mutex);
        sem_signal(&pc_full);         // Đánh thức Consumer nếu đang ngủ

        if (i % 3 == 0) schedule();   // Nhường CPU định kỳ để thấy rõ xen kẽ
    }
    sem_signal(&pc_done_sem);
    exit_process();
}

static void consumer_worker(unsigned long arg) {
    (void)arg;
    for (int i = 1; i <= PC_ITEMS; i++) {
        sem_wait(&pc_full);           // Ngủ nếu bộ đệm rỗng (full == 0)
        mutex_lock(&pc_mutex);

        int item = pc_buf[pc_out];
        printf("  \033[1;33m[Consumer]\033[0m Took %d <- slot[%d]\n", item, pc_out);
        pc_out = (pc_out + 1) % PC_BUF_SIZE;
        pc_sum_consumed += item;

        mutex_unlock(&pc_mutex);
        sem_signal(&pc_empty);        // Đánh thức Producer nếu đang ngủ

        schedule();                   // Chạy chậm hơn Producer để ép Producer đầy đệm & tự ngủ
    }
    sem_signal(&pc_done_sem);
    exit_process();
}

void prodcons_run_test(void) {
    pc_in = 0;
    pc_out = 0;
    pc_sum_produced = 0;
    pc_sum_consumed = 0;

    mutex_init(&pc_mutex);
    sem_init(&pc_empty, PC_BUF_SIZE);
    sem_init(&pc_full, 0);
    sem_init(&pc_done_sem, 0);

    printf("\033[1;36m[PROD-CONS]\033[0m Bounded Buffer (%d slots), %d items via 3 Semaphores/Mutex...\n",
           PC_BUF_SIZE, PC_ITEMS);

    copy_process(PF_KTHREAD, (unsigned long)&producer_worker, 0, 0);
    copy_process(PF_KTHREAD, (unsigned long)&consumer_worker, 0, 0);

    sem_wait(&pc_done_sem);
    sem_wait(&pc_done_sem);

    if (pc_sum_produced == pc_sum_consumed) {
        printf("  Result: Produced sum = %d, Consumed sum = %d (\033[1;32mPASS\033[0m - No lost/corrupted items)\n",
               pc_sum_produced, pc_sum_consumed);
    } else {
        printf("  Result: Produced sum = %d, Consumed sum = %d (\033[1;31mFAIL\033[0m)\n",
               pc_sum_produced, pc_sum_consumed);
    }
}
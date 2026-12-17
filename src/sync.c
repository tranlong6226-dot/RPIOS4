#include "sync.h"
#include "fork.h"
#include "irq.h"
#include "printf.h"
#include "panic.h"

/* Single core: save IRQ state before taking a guard. Never schedule with a
 * guard held. A queued or handed-off task keeps a reference until resume. */
static void enqueue(wait_queue_t *q) {
    if (q->count == SYNC_MAX_WAITERS) panic("Wait queue overflow");
    for (unsigned int i = 0; i < q->count; i++)
        if (q->tasks[(q->head+i) % SYNC_MAX_WAITERS] == current) panic("Duplicate waiter");
    q->tasks[q->tail] = current;
    q->tail = (q->tail+1) % SYNC_MAX_WAITERS;
    q->count++;
    current->sync_refs++;
    current->wait_granted = 0;
    current->wake_time_ms = ~0UL;
    current->sleep_reason = SLEEP_SYNC;
    current->state = TASK_SLEEPING;
}
static struct task_struct *grant(wait_queue_t *q) {
    if (!q->count) return 0;
    struct task_struct *p = q->tasks[q->head];
    q->tasks[q->head] = 0;
    q->head = (q->head+1) % SYNC_MAX_WAITERS;
    q->count--;
    if (!p || p->state != TASK_SLEEPING || !p->sync_refs) panic("Invalid waiter");
    p->wait_granted = 1;
    p->wake_time_ms = 0;
    p->sleep_reason = SLEEP_NONE;
    p->state = TASK_RUNNING;
    return p;
}
void mutex_init(mutex_t *m) {
    *m = (mutex_t){0};
}
void mutex_lock(mutex_t *m) {
    unsigned long flags = irq_save();
    spin_lock_raw(&m->guard.lock);
    if (!m->locked) {
        m->locked = 1;
        m->owner = current;
        current->sync_refs++;
    } else {
        if (m->owner == current) panic("Recursive mutex lock");
        enqueue(&m->queue);
        spin_unlock_raw(&m->guard.lock);
        schedule();
        if (!current->wait_granted || m->owner != current) panic("Mutex wake without grant");
        current->wait_granted = 0;
        irq_restore(flags);
        return;
    }
    spin_unlock_raw(&m->guard.lock);
    irq_restore(flags);
}
void mutex_unlock(mutex_t *m) {
    unsigned long flags = irq_save();
    spin_lock_raw(&m->guard.lock);
    if (!m->locked || m->owner != current || !current->sync_refs) panic("Mutex owner mismatch");
    current->sync_refs--;
    m->owner = grant(&m->queue);
    m->locked = m->owner != 0;
    spin_unlock_raw(&m->guard.lock);
    irq_restore(flags);
}
void sem_init(semaphore_t *s, int initial_count) {
    if (initial_count < 0) panic("Negative semaphore count");
    *s = (semaphore_t){.count = initial_count};
}
void sem_wait(semaphore_t *s) {
    unsigned long flags = irq_save();
    spin_lock_raw(&s->guard.lock);
    if (s->count > 0) {
        s->count--;
    } else {
        enqueue(&s->queue);
        spin_unlock_raw(&s->guard.lock);
        schedule();
        if (!current->wait_granted) panic("Semaphore wake without grant");
        current->wait_granted = 0;
        current->sync_refs--;
        irq_restore(flags);
        return;
    }
    spin_unlock_raw(&s->guard.lock);
    irq_restore(flags);
}
void sem_signal(semaphore_t *s) {
    unsigned long flags = irq_save();
    spin_lock_raw(&s->guard.lock);
    if (!grant(&s->queue)) {
        if (s->count == 0x7fffffff) panic("Semaphore overflow");
        s->count++;
    }
    spin_unlock_raw(&s->guard.lock);
    irq_restore(flags);
}
static int demo_busy;
static int demo_enter(void) {
    unsigned long flags = irq_save();
    if (demo_busy) { irq_restore(flags); printf("Synchronization demo busy.\n"); return -1; }
    demo_busy = 1;
    current->sync_refs++;
    irq_restore(flags);
    return 0;
}
static void demo_leave(void) {
    unsigned long flags = irq_save();
    current->sync_refs--;
    demo_busy = 0;
    irq_restore(flags);
}

// ================ DEMO 1: RACE CONDITION VS MUTEX ================

#define SYNC_ITERS 100

static volatile int shared_counter = 0;
static volatile int use_mutex_mode = 0;
static mutex_t test_mutex;
static semaphore_t sync_done_sem;

static void sync_worker(unsigned long id) {
    (void)id;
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
    if (demo_enter()) return;
    int expected = SYNC_ITERS * 2;
    mutex_init(&test_mutex);

    printf("\033[1;36m[SYNC]\033[0m Testing 2 concurrent workers (%d increments each, expected = %d)...\n",
           SYNC_ITERS, expected);

    // --- Lượt 1: Không dùng khóa (Lộ Race Condition) ---
    shared_counter = 0;
    use_mutex_mode = 0;
    sem_init(&sync_done_sem, 0);

    if (copy_kernel_pair((unsigned long)sync_worker, 1, (unsigned long)sync_worker, 2)) {
        printf("Worker allocation failed.\n"); demo_leave(); return;
    }

    sem_wait(&sync_done_sem);
    sem_wait(&sync_done_sem);

    printf("  1. Without Lock : counter = \033[1;31m%d\033[0m / %d (Race Condition! Lost %d updates)\n",
           shared_counter, expected, expected - shared_counter);

    // --- Lượt 2: Bật Blocking Mutex (An toàn tuyệt đối) ---
    shared_counter = 0;
    use_mutex_mode = 1;
    sem_init(&sync_done_sem, 0);

    if (copy_kernel_pair((unsigned long)sync_worker, 1, (unsigned long)sync_worker, 2)) {
        printf("Worker allocation failed.\n"); demo_leave(); return;
    }

    sem_wait(&sync_done_sem);
    sem_wait(&sync_done_sem);

    if (shared_counter == expected) {
        printf("  2. With Mutex   : counter = \033[1;32m%d\033[0m / %d (\033[1;32mPASS\033[0m - Blocking Mutex + dmb sy)\n",
       shared_counter, expected);
    } else {
        printf("  2. With Mutex   : counter = \033[1;31m%d\033[0m / %d (FAIL)\n",
               shared_counter, expected);
    }
    demo_leave();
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
    if (demo_enter()) return;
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

    if (copy_kernel_pair((unsigned long)producer_worker, 0, (unsigned long)consumer_worker, 0)) {
        printf("Worker allocation failed.\n"); demo_leave(); return;
    }

    sem_wait(&pc_done_sem);
    sem_wait(&pc_done_sem);

    if (pc_sum_produced == pc_sum_consumed) {
        printf("  Result: Produced sum = %d, Consumed sum = %d (\033[1;32mPASS\033[0m - No lost/corrupted items)\n",
               pc_sum_produced, pc_sum_consumed);
    } else {
        printf("  Result: Produced sum = %d, Consumed sum = %d (\033[1;31mFAIL\033[0m)\n",
               pc_sum_produced, pc_sum_consumed);
    }
    demo_leave();
}

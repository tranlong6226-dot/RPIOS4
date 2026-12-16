#ifdef RPIOS_TEST
#include "sync.h"
#include "fork.h"
#include "irq.h"
#include "ramfs.h"
#include "mm.h"
#include "timer.h"
#include "printf.h"
#include "panic.h"

static semaphore_t done, gate, ready;
static int busy;

static void fs_worker(unsigned long id)
{
    char data[32], result[33];
    const char *own = id ? "stress-b" : "stress-a";
    for (int iteration = 0; iteration < 1000; iteration++) {
        for (int i = 0; i < 32; i++) data[i] = 'a' + (iteration + (int)id) % 26;
        if (ramfs_write(own, data, 32) != 32 || ramfs_read(own, result, 33) != 32)
            panic("FS stress private file operation");
        for (int i = 0; i < 32; i++) if (data[i] != result[i]) panic("FS stress private data");
        ramfs_write("stress-shared", data, 32);
        int n = ramfs_read("stress-shared", result, 33);
        if (n < -1 || n > 32) panic("FS stress shared bounds");
        ramfs_delete("stress-shared");
        if (ramfs_delete(own)) panic("FS stress delete");
        if (iteration % 5 == 0) schedule();
    }
    sem_signal(&done);
    exit_process();
}
static void queue_worker(unsigned long arg)
{
    (void)arg;
    sem_signal(&ready);
    sem_wait(&gate);
    sem_signal(&done);
    exit_process();
}
void kernel_regression(void)
{
    unsigned long flags = irq_save();
    if (busy) { irq_restore(flags); printf("Regression busy.\n"); return; }
    busy = 1;
    current->sync_refs++;
    irq_restore(flags);
    sem_init(&done, 0);
    if (copy_kernel_pair((unsigned long)fs_worker, 0, (unsigned long)fs_worker, 1)) {
        printf("[REGRESSION] FAIL: cannot allocate filesystem workers\n");
        goto out;
    }
    sem_wait(&done);
    sem_wait(&done);
    ramfs_delete("stress-shared");
    printf("[REGRESSION] PASS: two workers, 2000 CRUD cycles\n");

    sem_init(&done, 0); sem_init(&gate, 0); sem_init(&ready, 0);
    preempt_disable();
    int started = 0;
    for (; started < 20; started++)
        if (copy_process(PF_KTHREAD, (unsigned long)queue_worker, 0, 0) < 0) break;
    preempt_enable();
    for (int i = 0; i < started; i++) sem_wait(&ready);
    unsigned long deadline = timer_get_uptime_ms() + 5000;
    for (;;) {
        flags = irq_save();
        unsigned int queued = gate.queue.count;
        irq_restore(flags);
        if (queued == (unsigned int)started) break;
        if (timer_get_uptime_ms() >= deadline) panic("Queue stress failed to sleep");
        sleep_process(1);
    }
    for (int i = 0; i < started; i++) sem_signal(&gate);
    for (int i = 0; i < started; i++) sem_wait(&done);
    printf("[REGRESSION] %s: %d queued waiters (old capacity was 15)\n", started == 20 ? "PASS" : "FAIL", started);
out:
    flags = irq_save();
    current->sync_refs--;
    busy = 0;
    irq_restore(flags);
}
#endif

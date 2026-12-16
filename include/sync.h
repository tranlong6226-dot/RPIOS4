#pragma once
#include "sche.h"

#define SYNC_MAX_WAITERS 16

typedef struct {
    volatile unsigned int lock;
} spinlock_t;

typedef struct {
    volatile int locked;
    struct task_struct *owner;
    struct task_struct *waiters[SYNC_MAX_WAITERS];
    int head;
    int tail;
    spinlock_t guard;
} mutex_t;

typedef struct {
    volatile int count;
    struct task_struct *waiters[SYNC_MAX_WAITERS];
    int head;
    int tail;
    spinlock_t guard;
} semaphore_t;

// Hàm Assembly nguyên tử ARMv8 (src/sync.S)
void spin_lock_raw(volatile unsigned int *lock);
void spin_unlock_raw(volatile unsigned int *lock);

// Blocking Mutex
void mutex_init(mutex_t *m);
void mutex_lock(mutex_t *m);
void mutex_unlock(mutex_t *m);

// Counting Semaphore
void sem_init(semaphore_t *s, int initial_count);
void sem_wait(semaphore_t *s);
void sem_signal(semaphore_t *s);

// Hai hàm demo gọi từ Syscall
void sync_run_test(void);
void prodcons_run_test(void);
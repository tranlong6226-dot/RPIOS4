#pragma once
#include "sche.h"
#define SYNC_MAX_WAITERS NR_TASKS

typedef struct { volatile unsigned int lock; } spinlock_t;
typedef struct {
    struct task_struct *tasks[SYNC_MAX_WAITERS];
    unsigned int head, tail, count;
} wait_queue_t;
typedef struct {
    int locked;
    struct task_struct *owner;
    wait_queue_t queue;
    spinlock_t guard;
} mutex_t;
typedef struct {
    int count;
    wait_queue_t queue;
    spinlock_t guard;
} semaphore_t;
void spin_lock_raw(volatile unsigned int *lock);
void spin_unlock_raw(volatile unsigned int *lock);
void mutex_init(mutex_t *m);
void mutex_lock(mutex_t *m);
void mutex_unlock(mutex_t *m);
void sem_init(semaphore_t *s, int initial_count);
void sem_wait(semaphore_t *s);
void sem_signal(semaphore_t *s);
void sync_run_test(void);
void prodcons_run_test(void);

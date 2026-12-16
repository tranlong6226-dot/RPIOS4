#include "fork.h"
#include "printf.h"
#include "utils.h"
#include "sche.h"
#include "mm.h"
#include "mini_uart.h"
#include "ramfs.h"
#include "timer.h"
#include "dma.h"
#include "sync.h"
#include "sys.h"

static char io_buf[RAMFS_MAX_SIZE];

int sys_write(char *buf) {
    preempt_disable();
    int ret = copy_string_from_user(io_buf, buf, sizeof(io_buf));
    if (!ret) printf("%s", io_buf);
    preempt_enable();
    return ret ? -14 : 0;
}

int sys_fork(void) {
    return copy_process(0, 0, 0, 0);
}

void sys_exit(void) {
    exit_process();
}

char sys_getc(void) {
    return uart_recv();
}

void sys_ps(void) {
    print_task_info();
}

void sys_mem(void) {
    print_mem_info();
}

void sys_fs_ls(void) {
    ramfs_ls();
}

int sys_fs_create(const char *name) {
    char kname[RAMFS_MAX_NAME];
    preempt_disable();
    int ret = copy_string_from_user(kname, name, sizeof(kname)) ? -14 : ramfs_create(kname);
    preempt_enable();
    return ret;
}

int sys_fs_read_at(const char *name, char *buf, int capacity, unsigned long offset) {
    if (capacity < 2 || capacity > RAMFS_MAX_SIZE) return -1;
    char kname[RAMFS_MAX_NAME];
    preempt_disable();
    int ret = -14;
    if (!copy_string_from_user(kname, name, sizeof(kname))) {
        ret = ramfs_read_at(kname, io_buf, capacity, offset);
        if (ret >= 0 && copy_to_user(buf, io_buf, (unsigned long)ret + 1)) ret = -14;
    }
    preempt_enable();
    return ret;
}

int sys_fs_read(const char *name, char *buf, int capacity) {
    if (capacity == 1) {
        char kname[RAMFS_MAX_NAME], zero = 0;
        preempt_disable();
        int ret = -14;
        if (!copy_string_from_user(kname, name, sizeof(kname))) {
            ret = ramfs_read(kname, io_buf, 1);
            if (ret >= 0 && copy_to_user(buf, &zero, 1)) ret = -14;
        }
        preempt_enable();
        return ret;
    }
    return sys_fs_read_at(name, buf, capacity, 0);
}

int sys_fs_write(const char *name, const char *buf, int len) {
    if (len < 0 || len >= RAMFS_MAX_SIZE) return -1;
    char kname[RAMFS_MAX_NAME];
    preempt_disable();
    int ret = -14;
    if (!copy_string_from_user(kname, name, sizeof(kname)) &&
        !copy_from_user(io_buf, buf, (unsigned long)len))
        ret = ramfs_write(kname, io_buf, len);
    preempt_enable();
    return ret;
}

int sys_fs_delete(const char *name) {
    char kname[RAMFS_MAX_NAME];
    preempt_disable();
    int ret = copy_string_from_user(kname, name, sizeof(kname)) ? -14 : ramfs_delete(kname);
    preempt_enable();
    return ret;
}

int sys_kill(int pid) {
    return kill_process(pid);
}

unsigned long sys_uptime(void) {
    return timer_get_uptime_ms();
}

void sys_sleep(unsigned long ms) {
    sleep_process(ms);
}

int sys_stop(int pid) {
    return stop_process(pid);
}

int sys_cont(int pid) {
    return cont_process(pid);
}

void sys_dma_test(unsigned long mode) {
#ifdef RPIOS_TEST
    dma_set_test_mode((unsigned int)mode & 15U);
#else
    (void)mode;
#endif
    dma_run_test();
#ifdef RPIOS_TEST
    dma_set_test_mode(0);
#endif
}

void sys_sync_test(unsigned long mode) {
#ifdef RPIOS_TEST
    if (mode == 1) { extern void kernel_regression(void); kernel_regression(); return; }
#else
    (void)mode;
#endif
    sync_run_test();
}

void sys_prodcons_test(void) {
    prodcons_run_test();
}

void *const sys_call_table[] = {
    sys_write,
    sys_fork,
    sys_exit,
    sys_getc,
    sys_ps,
    sys_mem,
    sys_fs_ls,
    sys_fs_create,
    sys_fs_read,
    sys_fs_write,
    sys_fs_delete,
    sys_kill,
    sys_uptime,
    sys_sleep,      // 13
    sys_stop,       // 14
    sys_cont,
    sys_dma_test,       // 16
    sys_sync_test,      // 17
    sys_prodcons_test,
    sys_fs_read_at
};
_Static_assert(sizeof(sys_call_table)/sizeof(sys_call_table[0]) == __NR_syscalls, "Syscall table size");

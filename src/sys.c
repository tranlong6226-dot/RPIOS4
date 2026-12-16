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

void sys_write(char *buf) {
    printf(buf);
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
    return ramfs_create(name);
}

int sys_fs_read(const char *name, char *buf, int max_len) {
    return ramfs_read(name, buf, max_len);
}

int sys_fs_write(const char *name, const char *buf, int len) {
    return ramfs_write(name, buf, len);
}

int sys_fs_delete(const char *name) {
    return ramfs_delete(name);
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

void sys_dma_test(void) {
    dma_run_test();
}

void sys_sync_test(void) {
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
    sys_prodcons_test
};
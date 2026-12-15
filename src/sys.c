#include "fork.h"
#include "printf.h"
#include "utils.h"
#include "sche.h"
#include "mm.h"

void sys_write(char *buf) {
    printf(buf);
}

int sys_fork() {
    return copy_process(0, 0, 0, 0);
}

void sys_exit() {
    exit_process();
}

void sys_print_mem(char *label, unsigned long addr, int val) {
    printf("%s -> VA: 0x%lx | Value: %d\n", label, addr, val);
}

void *const sys_call_table[] = {sys_write, sys_fork, sys_exit, sys_print_mem};
#pragma once

#define __NR_syscalls       3

#define SYS_WRITE_NUMBER    0
#define SYS_FORK_NUMBER     1
#define SYS_EXIT_NUMBER     2

#ifndef __ASSEMBLER__

void sys_write(char *buf);
int sys_fork(void);
void sys_exit(void);

void call_sys_write(char *buf);
int call_sys_fork(void);
void call_sys_exit(void);

#endif
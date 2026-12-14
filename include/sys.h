#pragma once

#define __NR_syscalls           4

#define SYS_WRITE_NUMBER        0
#define SYS_MALLOC_NUMBER       1
#define SYS_CLONE_NUMBER        2
#define SYS_EXIT_NUMBER         3

#ifndef __ASSEMBLER__

void sys_write(char *buf);
int sys_clone(unsigned long stack);
unsigned long sys_malloc(void);
void sys_exit(void);

void call_sys_write(char *buf);
int call_sys_clone(unsigned long fn, unsigned long arg, unsigned long stack);
unsigned long call_sys_malloc(void);
void call_sys_exit(void);

#endif
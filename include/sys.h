#pragma once

#define __NR_syscalls           20

#define SYS_WRITE_NUMBER        0
#define SYS_FORK_NUMBER         1
#define SYS_EXIT_NUMBER         2
#define SYS_GETC_NUMBER         3
#define SYS_PS_NUMBER           4
#define SYS_MEM_NUMBER          5
#define SYS_FS_LS_NUMBER        6
#define SYS_FS_CREATE_NUMBER    7
#define SYS_FS_READ_NUMBER      8
#define SYS_FS_WRITE_NUMBER     9
#define SYS_FS_DELETE_NUMBER    10

#define SYS_KILL_NUMBER         11
#define SYS_UPTIME_NUMBER       12

#define SYS_SLEEP_NUMBER        13
#define SYS_STOP_NUMBER         14
#define SYS_CONT_NUMBER         15
#define SYS_DMA_TEST_NUMBER     16

#define SYS_SYNC_TEST_NUMBER      17
#define SYS_PRODCONS_TEST_NUMBER  18
#define SYS_FS_READ_AT_NUMBER    19

#ifndef __ASSEMBLER__

int sys_write(char *buf);
int sys_fork(void);
void sys_exit(void);
char sys_getc(void);
void sys_ps(void);
void sys_mem(void);
void sys_fs_ls(void);
int sys_fs_create(const char *name);
int sys_fs_read(const char *name, char *buf, int max_len);
int sys_fs_write(const char *name, const char *buf, int len);
int sys_fs_delete(const char *name);

int call_sys_write(char *buf);
int call_sys_fork(void);
void call_sys_exit(void);
char call_sys_getc(void);
void call_sys_ps(void);
void call_sys_mem(void);
void call_sys_fs_ls(void);
int call_sys_fs_create(const char *name);
int call_sys_fs_read(const char *name, char *buf, int max_len);
int call_sys_fs_write(const char *name, const char *buf, int len);
int call_sys_fs_delete(const char *name);
int sys_kill(int pid);
unsigned long sys_uptime(void);
int call_sys_kill(int pid);
unsigned long call_sys_uptime(void);


void call_sys_sleep(unsigned long ms);
int call_sys_stop(int pid);
int call_sys_cont(int pid);

void sys_dma_test(unsigned long mode);
void call_sys_dma_test(void);
#ifdef RPIOS_TEST
void call_sys_dma_test_mode(unsigned long mode);
void call_sys_regression(unsigned long mode);
#endif

void call_sys_sync_test(void);
void call_sys_prodcons_test(void);
int sys_fs_read_at(const char *name, char *buf, int capacity, unsigned long offset);
int call_sys_fs_read_at(const char *name, char *buf, int capacity, unsigned long offset);
void sys_sync_test(unsigned long mode);
void sys_prodcons_test(void);


#endif

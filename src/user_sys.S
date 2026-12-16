#include "sys.h"

.globl call_sys_write
call_sys_write:
    mov w8, #SYS_WRITE_NUMBER
    svc #0
    ret

.globl call_sys_fork
call_sys_fork:
    mov w8, #SYS_FORK_NUMBER
    svc #0
    ret

.globl call_sys_exit
call_sys_exit:
    mov w8, #SYS_EXIT_NUMBER
    svc #0
    ret

.globl call_sys_getc
call_sys_getc:
    mov w8, #SYS_GETC_NUMBER
    svc #0
    ret

.globl call_sys_ps
call_sys_ps:
    mov w8, #SYS_PS_NUMBER
    svc #0
    ret

.globl call_sys_mem
call_sys_mem:
    mov w8, #SYS_MEM_NUMBER
    svc #0
    ret

.globl call_sys_fs_ls
call_sys_fs_ls:
    mov w8, #SYS_FS_LS_NUMBER
    svc #0
    ret

.globl call_sys_fs_create
call_sys_fs_create:
    mov w8, #SYS_FS_CREATE_NUMBER
    svc #0
    ret

.globl call_sys_fs_read
call_sys_fs_read:
    mov w8, #SYS_FS_READ_NUMBER
    svc #0
    ret

.globl call_sys_fs_write
call_sys_fs_write:
    mov w8, #SYS_FS_WRITE_NUMBER
    svc #0
    ret

.globl call_sys_fs_delete
call_sys_fs_delete:
    mov w8, #SYS_FS_DELETE_NUMBER
    svc #0
    ret

.globl call_sys_kill
call_sys_kill:
    mov w8, #SYS_KILL_NUMBER
    svc #0
    ret

.globl call_sys_uptime
call_sys_uptime:
    mov w8, #SYS_UPTIME_NUMBER
    svc #0
    ret

.globl call_sys_sleep
call_sys_sleep:
    mov w8, #SYS_SLEEP_NUMBER
    svc #0
    ret

.globl call_sys_stop
call_sys_stop:
    mov w8, #SYS_STOP_NUMBER
    svc #0
    ret

.globl call_sys_cont
call_sys_cont:
    mov w8, #SYS_CONT_NUMBER
    svc #0
    ret

.globl call_sys_dma_test
call_sys_dma_test:
    mov x0, #0
#ifdef RPIOS_TEST
.globl call_sys_dma_test_mode
call_sys_dma_test_mode:
#endif
    mov w8, #SYS_DMA_TEST_NUMBER
    svc #0
    ret

.globl call_sys_sync_test
call_sys_sync_test:
    mov x0, #0
#ifdef RPIOS_TEST
.globl call_sys_regression
call_sys_regression:
#endif
    mov w8, #SYS_SYNC_TEST_NUMBER
    svc #0
    ret

.globl call_sys_prodcons_test
call_sys_prodcons_test:
    mov w8, #SYS_PRODCONS_TEST_NUMBER
    svc #0
    ret

.globl call_sys_fs_read_at
call_sys_fs_read_at:
    mov w8, #SYS_FS_READ_AT_NUMBER
    svc #0
    ret

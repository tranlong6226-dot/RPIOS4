#include "sys.h"

.globl call_sys_write
call_sys_write:
    mov w8, #SYS_WRITE_NUMBER
    svc #0
    ret

.globl call_sys_malloc
call_sys_malloc:
    mov w8, #SYS_MALLOC_NUMBER
    svc #0
    ret

.globl call_sys_exit
call_sys_exit:
    mov w8, #SYS_EXIT_NUMBER
    svc #0
    ret

.globl call_sys_clone
call_sys_clone:
    /* Lưu tham số cho tiến trình con trước khi x0 bị ghi đè */
    mov x10, x0                 /* fn */
    mov x11, x1                 /* arg */
    mov x12, x2                 /* stack */

    /* Thực hiện syscall clone */
    mov x0, x2                  /* stack là tham số duy nhất cho sys_clone */
    mov x8, #SYS_CLONE_NUMBER
    svc 0x0

    cmp x0, #0
    beq thread_start
    ret                         /* Tiến trình cha (x0 = pid != 0) quay về */

thread_start:
    mov x29, 0                  /* Xóa frame pointer cho tiến trình con */

    /* Gọi fn(arg) */
    mov x0, x11
    blr x10

    /* Tự động gọi exit khi hàm con chạy xong */
    mov x8, #SYS_EXIT_NUMBER
    svc 0x0
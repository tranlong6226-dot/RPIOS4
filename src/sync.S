.globl spin_lock_raw
spin_lock_raw:
    mov     w2, #1
    str     w2, [x0]        // Đặt cờ khóa = 1 (đã được bảo vệ bởi irq_disable trên Core 0)
    dmb     sy              // Hàng rào bộ nhớ đảm bảo thứ tự truy cập
    ret

.globl spin_unlock_raw
spin_unlock_raw:
    dmb     sy              // Đảm bảo thao tác trong vùng găng hoàn tất trước khi mở khóa
    str     wzr, [x0]       // Đặt cờ khóa = 0
    dmb     sy
    ret
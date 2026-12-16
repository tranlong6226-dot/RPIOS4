.globl spin_lock_raw
spin_lock_raw:
    mov w2, #1
1:
    ldaxr w1, [x0]
    cbnz w1, 1b
    stxr w1, w2, [x0]
    cbnz w1, 1b
    ret
.globl spin_unlock_raw
spin_unlock_raw:
    stlr wzr, [x0]
    ret

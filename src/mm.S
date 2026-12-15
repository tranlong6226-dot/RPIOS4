.globl memzero
memzero:
    str xzr, [x0], #8
    subs x1, x1, #8
    b.gt memzero
    ret

.globl set_pgd
set_pgd:
    msr ttbr0_el1, x0
    tlbi vmalle1is
    DSB ISH
    isb
    ret



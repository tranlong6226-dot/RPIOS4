#include "mm.h"
#include "mmu.h"
#include "sysregs.h"
#include "peripherals/base.h"

.section ".text.boot"

.globl _start
_start:
    mrs x0, mpidr_el1
    and x0, x0, #0xFF
    cbz x0, master
    b proc_hang

master:
    ldr x0, =SCTLR_VALUE_MMU_DISABLED
    msr sctlr_el1, x0

    ldr x0, =HCR_VALUE
    msr hcr_el2, x0

    ldr x0, =SCR_VALUE
    msr scr_el3, x0

    ldr x0, =SPSR_VALUE
    msr spsr_el3, x0

    adr x0, el1_entry
    msr elr_el3, x0

    eret

el1_entry:
    adrp x0, bss_begin
    add x0, x0, :lo12:bss_begin
    adrp x1, bss_end
    add x1, x1, :lo12:bss_end
    sub x1, x1, x0
    bl memzero

    bl __create_page_tables

    mov x0, #VA_START
    add sp, x0, #LOW_MEMORY

    adrp x0, pg_dir
    msr ttbr1_el1, x0
    msr ttbr0_el1, x0               // Identity mapping tam cho Pi 4

    ldr x0, =(TCR_VALUE)
    msr tcr_el1, x0

    ldr x0, =(MAIR_VALUE)
    msr mair_el1, x0

    ldr x2, =kernel_main            // Bat buoc lay dia chi ao truoc khi bat MMU

    tlbi vmalle1                    // Xoa TLB cu
    dsb ish
    isb

    ldr x0, =SCTLR_VALUE_MMU_ENABLED
    msr sctlr_el1, x0
    isb

    br x2

proc_hang:
    wfe
    b proc_hang

/* Macro dien hang loat Block Descriptor 2MB qua 4 bang PMD lien tiep */
.macro create_block_map, tbl, phys, start, end, flags, tmp1
    lsr \start, \start, #SECTION_SHIFT
    lsr \end, \end, #SECTION_SHIFT
    lsr \phys, \phys, #SECTION_SHIFT
    mov \tmp1, #\flags
    orr \phys, \tmp1, \phys, lsl #SECTION_SHIFT
9999:
    str \phys, [\tbl, \start, lsl #3]
    add \start, \start, #1
    add \phys, \phys, #SECTION_SIZE
    cmp \start, \end
    b.ls 9999b
.endm

__create_page_tables:
    mov x29, x30                    // Luu dia chi tra ve

    adrp x0, pg_dir
    mov x1, #PG_DIR_SIZE
    bl memzero

    adrp x0, pg_dir                 // x0 = PGD
    add x1, x0, #PAGE_SIZE          // x1 = PUD
    orr x2, x1, #MM_TYPE_PAGE_TABLE
    str x2, [x0]                    // PGD[0] -> PUD

    // Noi 4 o PUD[0..3] toi 4 bang PMD (moi bang 1 GB -> tong 4 GB)
    add x2, x1, #PAGE_SIZE          // x2 = PMD_0
    mov x3, #0
1:
    orr x4, x2, #MM_TYPE_PAGE_TABLE
    str x4, [x1, x3, lsl #3]        // PUD[i] -> PMD_i
    add x2, x2, #PAGE_SIZE
    add x3, x3, #1
    cmp x3, #4
    b.lt 1b

    // x0 tro vao PMD_0 (4 bang PMD lien tiep = 2048 o x 2MB = 4GB)
    add x0, x1, #PAGE_SIZE

    // 1. RAM thuong: 0x0 -> (DEVICE_BASE - 2MB)
    mov x1, xzr
    mov x2, xzr
    ldr x3, =(DEVICE_BASE - SECTION_SIZE)
    create_block_map x0, x1, x2, x3, MMU_FLAGS, x4

    // 2. Ngoai vi Pi 4: DEVICE_BASE (0xFC000000) -> (4GB - 2MB)
    ldr x1, =DEVICE_BASE
    ldr x2, =DEVICE_BASE
    ldr x3, =(PHYS_MEMORY_SIZE - SECTION_SIZE)
    create_block_map x0, x1, x2, x3, MMU_DEVICE_FLAGS, x4

    mov x30, x29                    // Khoi phuc dia chi tra ve
    ret
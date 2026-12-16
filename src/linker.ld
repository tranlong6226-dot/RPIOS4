ENTRY(_start)
PHDRS {
    boot PT_LOAD FLAGS(5);
    utext PT_LOAD FLAGS(5);
    uro PT_LOAD FLAGS(4);
    udata PT_LOAD FLAGS(6);
    ktext PT_LOAD FLAGS(5);
    kro PT_LOAD FLAGS(4);
    kdata PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = 0xffff000000080000;
    .text.boot : { *(.text.boot) } :boot
    . = ALIGN(4096);
    user_begin = .;
    .text.user : { *user_c.o(.text*) *user_parse_c.o(.text*) *user_tests_c.o(.text*) *user_sys_s.o(.text*) } :utext
    . = ALIGN(4096);
    user_ro_begin = .;
    .rodata.user : { *user_c.o(.rodata*) *user_parse_c.o(.rodata*) *user_tests_c.o(.rodata*) *user_sys_s.o(.rodata*) } :uro
    . = ALIGN(4096);
    user_rw_begin = .;
    .data.user : { *user_c.o(.data*) *user_parse_c.o(.data*) *user_tests_c.o(.data*) *user_sys_s.o(.data*) } :udata
    user_file_end = .;
    .bss.user (NOLOAD) : { *user_c.o(.bss* COMMON) *user_parse_c.o(.bss* COMMON) *user_tests_c.o(.bss* COMMON) *user_sys_s.o(.bss*) } :udata
    . = ALIGN(4096);
    user_end = .;
    ASSERT((user_end - user_begin) / 4096 + 1 <= 16, "User image exceeds mapping metadata")
    .text : { *(.text*) } :ktext
    .rodata : { *(.rodata*) } :kro
    .data : { *(.data*) } :kdata
    . = ALIGN(8);
    bss_begin = .;
    .bss (NOLOAD) : { *(.bss* COMMON) } :kdata
    bss_end = .;
    . = ALIGN(4096);
    pg_dir = .;
    .data.pgd (NOLOAD) : { . += 6 * 4096; } :kdata
    kernel_end = .;
    boot_stack_bottom = 0xffff0000003fc000;
    boot_stack_top = 0xffff000000400000;
    ASSERT(kernel_end <= boot_stack_bottom, "Kernel overlaps reserved initial stack")
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}

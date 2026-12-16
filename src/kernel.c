#include "common.h"
#include "mini_uart.h"
#include "printf.h"
#include "irq.h"
#include "timer.h"
#include "utils.h"
#include "sche.h"
#include "fork.h"
#include "sys.h"
#include "user.h"
#include "ramfs.h"
#include "firmware.h"
#include "mm.h"



typedef struct __attribute__((packed)) {
    unsigned char a;
    unsigned char b;
    unsigned char c;
    unsigned int  d;
} align_check_t;

u32 get_el();

extern unsigned long user_begin;
extern unsigned long user_end;

void putc(void *p, char c) {
    if (c == '\n') {
        uart_send('\r');
    }

    uart_send(c);
}

void kernel_process() {
    printf("Kernel process started. EL %d\n", get_el());
    unsigned long begin = (unsigned long)&user_begin;
    unsigned long end = (unsigned long)&user_end;
    unsigned long process = (unsigned long)&user_process;
#ifdef RPIOS_INIT_FAIL_AFTER
    memory_fail_after(RPIOS_INIT_FAIL_AFTER);
#endif
    int err = move_to_user_mode(begin, end - begin, process - begin);
#ifdef RPIOS_INIT_FAIL_AFTER
    memory_fail_after(-1);
#endif
    if (err < 0) {
        printf("Error while moving process to user mode\n");
        exit_process();
    }
}

void kernel_main() {
    uart_init();
    init_printf(0, putc);

#if RPI_VERSION == 3
    printf("\tBoard: Raspberry PI 3\n");
#elif RPI_VERSION == 4
    printf("\tBoard: Raspberry PI 4\n");
#endif

 

    firmware_init();
    current->run_start_us = timer_get_ticks();
    extern unsigned long boot_stack_bottom;
    boot_stack_bottom = 0x535441434b474152UL;
    irq_init_vectors();
    timer_init();
    ramfs_init();
#ifdef RPIOS_TEST
    extern void kernel_run_tests(void);
    kernel_run_tests();
#endif
    enable_interrupt_controller();
    irq_enable();

    int res = copy_process(PF_KTHREAD, (unsigned long)&kernel_process, 0, 0);
    if (res < 0) {
        printf("Error while starting kernel process\n");
        irq_disable();
        for (;;) asm volatile("wfe");
    }

    while (1) {
       schedule();
    }
}
#include "common.h"
#include "mini_uart.h"
#include "printf.h"
#include "irq.h"
#include "timer.h"
#include "utils.h"
#include "sche.h"
#include "fork.h"
#include "sys.h"



typedef struct __attribute__((packed)) {
    unsigned char a;
    unsigned char b;
    unsigned char c;
    unsigned int  d;
} align_check_t;

u32 get_el();

void putc(void *p, char c) {
    if (c == '\n') {
        uart_send('\r');
    }

    uart_send(c);
}

void user_process1(char *array) {
    char buf[2] = {0};
    while (1) {
        for (int i = 0; i < 5; i++) {
            buf[0] = array[i];
            call_sys_write(buf);
            delay(100000);
        }
    }
}

void user_process() {
    char buf[30] = {0};
    tfp_sprintf(buf, "User process started\n");
    call_sys_write(buf);

    unsigned long stack = call_sys_malloc();
    if ((long)stack < 0) {
        printf("Error while allocating stack for process 1\n");
        return;
    }
    int err = call_sys_clone((unsigned long)&user_process1, (unsigned long)"12345", stack);
    if (err < 0) {
        printf("Error while cloning process 1\n");
        return;
    }

    stack = call_sys_malloc();
    if ((long)stack < 0) {
        printf("Error while allocating stack for process 2\n");
        return;
    }
    err = call_sys_clone((unsigned long)&user_process1, (unsigned long)"abcde", stack);
    if (err < 0) {
        printf("Error while cloning process 2\n");
        return;
    }

    call_sys_exit();
}

void kernel_process() {
    printf("Kernel process started. EL %d\n", get_el());
    int err = move_to_user_mode((unsigned long)&user_process);
    if (err < 0) {
        printf("Error while moving process to user mode\n");
    }
}

void kernel_main() {
    // uart_init();
    // init_printf(0, putc);
    // printf("\nRaspberry PI Bare Metal OS Initializing...\n");


    uart_init();
    init_printf(0, putc);
    printf("\n=== STAGE 1: MMU KERNEL TEST ===\n");

#if RPI_VERSION == 3
    printf("\tBoard: Raspberry PI 3\n");
#endif

#if RPI_VERSION == 4
    printf("\tBoard: Raspberry PI 4\n");
#endif

    // printf("\nException Level: %d\n", get_el());

    // irq_init_vectors();
    // timer_init();
    // enable_interrupt_controller();
    // irq_enable();

    // int res = copy_process(PF_KTHREAD, (unsigned long)&kernel_process, 0, 0);
    // if (res < 0) {
    //     printf("error while starting kernel process\n");
    //     return;
    // }


    printf("Current EL: %d\n", get_el());
    printf("kernel_main addr: 0x%lx\n", (unsigned long)&kernel_main);

    // Test 3: Unaligned access (chi chay duoc khi MMU thuc su ON)
    unsigned char raw[7] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70};
    align_check_t ac;
    unsigned char *dst = (unsigned char *)&ac;
    for (int i = 0; i < 7; i++) {
        dst[i] = raw[i];
    }
    printf("Packed struct test: a=%x b=%x c=%x d=%x\n", ac.a, ac.b, ac.c, ac.d);
    printf("STAGE 1 PASSED!\n");
    

    while (1) {
      //  schedule();
    }
}
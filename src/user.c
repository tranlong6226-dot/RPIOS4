#include "user.h"
#include "sys.h"

#define TEST_SECURITY_FAULT 1

// void user_delay(unsigned long count) {
//     while (count--) {
//         asm volatile("nop");
//     }
// }

// void loop(char *str) {
//     char buf[2];
//     buf[1] = '\0';
//     while (1) {
//         for (int i = 0; i < 5; i++) {
//             buf[0] = str[i];
//             call_sys_write(buf);
//             user_delay(500000);
//         }
//     }
// }

void user_delay(unsigned long count) {
    while (count--) {
        asm volatile("nop");
    }
}

void loop(char *str) {
    char buf[2];
    buf[1] = '\0';
    while (1) {
        for (int i = 0; i < 5; i++) {
            buf[0] = str[i];
            call_sys_write(buf);
            user_delay(500000);
        }
    }
}

// void user_process() {
//     char tag[6];
//     tag[0] = 'O'; tag[1] = 'R'; tag[2] = 'I'; tag[3] = 'G'; tag[4] = '\n'; tag[5] = '\0';

//     call_sys_write("STAGE 3: User process started\n");

//     int pid = call_sys_fork();
//     if (pid < 0) {
//         call_sys_write("Error during fork 1\n");
//         call_sys_exit();
//         return;
//     }
//     if (pid == 0) {
//         tag[0] = '1'; // Sua bien tren Stack cua Child 1
//         call_sys_write("Child 1 tag: ");
//         call_sys_write(tag);
//         loop("12345");
//     }

//     user_delay(1000000); // Cho Child 1 co thoi gian chay va sua tag
//     call_sys_write("Parent tag (must still be ORIG): ");
//     call_sys_write(tag);

//     pid = call_sys_fork();
//     if (pid < 0) {
//         call_sys_write("Error during fork 2\n");
//         call_sys_exit();
//         return;
//     }
//     if (pid == 0) {
//         tag[0] = '2'; // Sua bien tren Stack cua Child 2
//         call_sys_write("Child 2 tag: ");
//         call_sys_write(tag);
//         loop("abcde");
//     }

//     call_sys_exit();
// }

void user_process() {
    call_sys_write("\n=== DEMO 1: DEMAND PAGING (LAZY ALLOCATION) ===\n");
    volatile int *p1 = (volatile int *)0x3000;
    volatile int *p2 = (volatile int *)0x4000;
    *p1 = 111; // Kich hoat Page Fault cap trang 0x3000
    *p2 = 222; // Kich hoat Page Fault cap trang 0x4000
    call_sys_print_mem("Dynamic Page 1", (unsigned long)p1, *p1);
    call_sys_print_mem("Dynamic Page 2", (unsigned long)p2, *p2);

    call_sys_write("\n=== DEMO 2: VIRTUAL MEMORY ISOLATION (FORK) ===\n");
    volatile int secret = 100;
    call_sys_print_mem("Before fork (Parent)", (unsigned long)&secret, secret);

    int pid = call_sys_fork();
    if (pid < 0) {
        call_sys_write("Fork failed!\n");
        call_sys_exit();
        return;
    }

    if (pid == 0) {
        // Tien trinh Con doi gia tri tai CUNG dia chi ao &secret
        secret = 999;
        call_sys_print_mem("Child  (modified)   ", (unsigned long)&secret, secret);
        loop("12345");
    }

    // Cho tien trinh Con chay va sua secret xong
    user_delay(2000000);
    call_sys_print_mem("Parent (untouched)  ", (unsigned long)&secret, secret);

#if TEST_SECURITY_FAULT
    call_sys_write("\n=== DEMO 3: KERNEL MEMORY PROTECTION ===\n");
    call_sys_write("Attempting illegal write to Kernel VA 0xffff000000080000...\n");
    volatile unsigned long *kernel_addr = (volatile unsigned long *)0xffff000000080000;
    *kernel_addr = 0xDEADBEEF; // Se bi MMU chan ngay lap tuc!
    call_sys_write("ERROR: Should never reach here!\n");
#else
    int pid2 = call_sys_fork();
    if (pid2 == 0) {
        loop("abcde");
    }
#endif

    call_sys_exit();
}
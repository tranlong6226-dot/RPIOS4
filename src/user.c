#include "user.h"
#include "sys.h"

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

void user_process() {
    char tag[6];
    tag[0] = 'O'; tag[1] = 'R'; tag[2] = 'I'; tag[3] = 'G'; tag[4] = '\n'; tag[5] = '\0';

    call_sys_write("STAGE 3: User process started\n");

    int pid = call_sys_fork();
    if (pid < 0) {
        call_sys_write("Error during fork 1\n");
        call_sys_exit();
        return;
    }
    if (pid == 0) {
        tag[0] = '1'; // Sua bien tren Stack cua Child 1
        call_sys_write("Child 1 tag: ");
        call_sys_write(tag);
        loop("12345");
    }

    user_delay(1000000); // Cho Child 1 co thoi gian chay va sua tag
    call_sys_write("Parent tag (must still be ORIG): ");
    call_sys_write(tag);

    pid = call_sys_fork();
    if (pid < 0) {
        call_sys_write("Error during fork 2\n");
        call_sys_exit();
        return;
    }
    if (pid == 0) {
        tag[0] = '2'; // Sua bien tren Stack cua Child 2
        call_sys_write("Child 2 tag: ");
        call_sys_write(tag);
        loop("abcde");
    }

    call_sys_exit();
}
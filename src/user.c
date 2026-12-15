#include "user.h"
#include "sys.h"

void user_delay(unsigned long count) {
    while (count--) {
        asm volatile("nop");
    }
}

void user_process() {
    char msg[32] = "STAGE 2: EL0 + PAGE FAULT OK!\n";
    while (1) {
        call_sys_write(msg);
        user_delay(5000000);
    }
}
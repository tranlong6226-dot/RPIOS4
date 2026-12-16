#include "printf.h"
#include "peripherals/timer.h"
#include "peripherals/irq.h"
#include "peripherals/uart_aux.h"
#include "sche.h"

const u32 interval_1 = 200000;
u32 cur_val_1 = 0;

const u32 interval_3 = CLOCKHZ / 4;
u32 cur_val_3 = 0;

void timer_init() {
    cur_val_1 = REGS_TIMER->counter_lo;
    cur_val_1 += interval_1;
    REGS_TIMER->compare[1] = cur_val_1;

    cur_val_3 = REGS_TIMER->counter_lo;
    cur_val_3 += interval_3;
    REGS_TIMER->compare[3] = cur_val_3;
}

void handle_timer_1() {
    REGS_TIMER->control_status = SYS_TIMER_IRQ_1;
    cur_val_1 += interval_1;
    u32 now = REGS_TIMER->counter_lo;
    if ((int32_t)(cur_val_1 - now) <= 0)
        cur_val_1 = now + interval_1;
    REGS_TIMER->compare[1] = cur_val_1;



    timer_tick(); // Gọi Scheduler mỗi khi Timer 1 nổ
}

void handle_timer_3() {
    REGS_TIMER->control_status = SYS_TIMER_IRQ_3;
    cur_val_3 += interval_3;
    u32 now = REGS_TIMER->counter_lo;
    if ((int32_t)(cur_val_3 - now) <= 0)
        cur_val_3 = now + interval_3;
    REGS_TIMER->compare[3] = cur_val_3;

    //printf("Timer 3 received.\n");
}

u64 timer_get_ticks() {
    u32 hi = REGS_TIMER->counter_hi;
    u32 lo = REGS_TIMER->counter_lo;

    //double check hi value didn't change after setting it...
    if (hi != REGS_TIMER->counter_hi) {
        hi = REGS_TIMER->counter_hi;
        lo = REGS_TIMER->counter_lo;
    }

    return ((u64)hi << 32) | lo;
}

//sleep in milliseconds.
void timer_sleep(u32 ms) {
    u64 start = timer_get_ticks();

    while(timer_get_ticks() < start + ((u64)ms * 1000)) {

    }
}

unsigned long timer_get_uptime_ms(void) {
    unsigned int hi = REGS_TIMER->counter_hi;
    unsigned int lo = REGS_TIMER->counter_lo;
    // Tránh đọc lệch khi counter_lo vừa tràn sang counter_hi
    if (hi != REGS_TIMER->counter_hi) {
        hi = REGS_TIMER->counter_hi;
        lo = REGS_TIMER->counter_lo;
    }
    unsigned long ticks = ((unsigned long)hi << 32) | lo;
    return ticks / 1000; // 1 MHz -> chia 1000 ra millisecond
}
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "peripherals/timer.h"
#include "peripherals/irq.h"
#include "timer.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL IRQ: %s\n",#x);exit(1); } } while(0)
struct timer_regs host_timer_regs;
arm_irq_regs host_irq_regs;
static int dma_handled, ticks, require_order;
extern u32 cur_val_1, cur_val_3;
void handle_irq(void);
void enable_interrupt_controller(void);
void tfp_printf(char *fmt, ...) { (void)fmt; }
void handle_dma_irq(void) { dma_handled++; }
void timer_tick(void) {
    ticks++;
    if(require_order) CHECK(dma_handled==1 && host_timer_regs.compare[3]==1250100);
}
int main(void) {
    enable_interrupt_controller();
    CHECK(host_irq_regs.irq0_enable_0==(DMA5_IRQ|SYS_TIMER_IRQ_1|SYS_TIMER_IRQ_3));
    host_timer_regs.counter_lo=100;
    timer_init();
    host_timer_regs.control_status=10;
    handle_timer_1();
    CHECK(host_timer_regs.control_status==2 && ticks==1);
    host_timer_regs.control_status=10;
    handle_timer_3();CHECK(host_timer_regs.control_status==8);
    cur_val_1=0;host_timer_regs.counter_lo=1000000;
    handle_timer_1();CHECK(host_timer_regs.compare[1]==1200000);
    cur_val_1=0xfffffff0U;host_timer_regs.counter_lo=0xfffffff8U;
    handle_timer_1();CHECK(host_timer_regs.compare[1]==(u32)(0xfffffff0U+200000U));
    cur_val_1=0;cur_val_3=0;host_timer_regs.counter_lo=1000100;
    host_irq_regs.irq0_pending_0=DMA5_IRQ|SYS_TIMER_IRQ_1|SYS_TIMER_IRQ_3|(1U<<27);
    host_irq_regs.irq0_pending_1=8;host_irq_regs.irq0_pending_2=4;
    require_order=1;handle_irq();require_order=0;
    CHECK(host_irq_regs.irq0_disable_0==(1U<<27));
    CHECK(host_irq_regs.irq0_disable_1==8 && host_irq_regs.irq0_disable_2==4);
    host_timer_regs.counter_hi=2;host_timer_regs.counter_lo=3;
    CHECK(timer_get_ticks()==((uint64_t)2<<32)+3);
    CHECK(timer_get_uptime_ms()==(((uint64_t)2<<32)+3)/1000);
    puts("PASS: production timer W1C, missed compare/wrap, 64-bit uptime, IRQ dispatch and masking");
    return 0;
}

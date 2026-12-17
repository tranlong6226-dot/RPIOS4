#include "utils.h"
#include "printf.h"
#include "entry.h"
#include "peripherals/irq.h"
#include "peripherals/uart_aux.h"
#include "mini_uart.h"
#include "timer.h"
#include "dma.h"

const char entry_error_messages[19][32] = {
	"SYNC_INVALID_EL1t",
	"IRQ_INVALID_EL1t",		
	"FIQ_INVALID_EL1t",		
	"ERROR_INVALID_EL1T",		

	"SYNC_INVALID_EL1h",
	"IRQ_INVALID_EL1h",		
	"FIQ_INVALID_EL1h",		
	"ERROR_INVALID_EL1h",		

	"SYNC_INVALID_EL0_64",		
	"IRQ_INVALID_EL0_64",		
	"FIQ_INVALID_EL0_64",		
	"ERROR_INVALID_EL0_64",	

	"SYNC_INVALID_EL0_32",		
	"IRQ_INVALID_EL0_32",		
	"FIQ_INVALID_EL0_32",		
	"ERROR_INVALID_EL0_32",	

    "SYNC_ERROR",
    "SYSCALL_ERROR",
    "DATA_ABORT_ERROR"
};

void show_invalid_entry_message(u32 type, u64 esr, u64 address) {
    printf("ERROR CAUGHT: %s - %d, ESR: %lx, Address: %lx\n",
        entry_error_messages[type], type, esr, address);
}

void show_data_abort_message(u64 esr, u64 far, u64 pc) {
    printf("DATA_ABORT: ESR=0x%lx FAR=0x%lx ELR=0x%lx\n", esr, far, pc);
}

void enable_interrupt_controller() {
    #if RPI_VERSION == 4
        REGS_IRQ->irq0_disable_0 = ~0U;
        REGS_IRQ->irq0_disable_1 = ~0U;
        REGS_IRQ->irq0_disable_2 = 0xffffU;
        REGS_IRQ->irq0_enable_0 = SYS_TIMER_IRQ_1 | SYS_TIMER_IRQ_3 | DMA5_IRQ | AUX_IRQ;
    #endif

    #if RPI_VERSION == 3
        REGS_IRQ->irq0_enable_1 = SYS_TIMER_IRQ_1 | SYS_TIMER_IRQ_3 | DMA5_IRQ | AUX_IRQ;
    #endif
}

void handle_irq() {
    u32 irq;

#if RPI_VERSION == 4
    irq = REGS_IRQ->irq0_pending_0;
#endif

#if RPI_VERSION == 3
    irq = REGS_IRQ->irq0_pending_1;
#endif

    const u32 known = DMA5_IRQ | SYS_TIMER_IRQ_1 | SYS_TIMER_IRQ_3 | AUX_IRQ;
    static u32 unknown_seen[3];
#if RPI_VERSION == 4
    u32 extra[3] = {irq & ~known, REGS_IRQ->irq0_pending_1, REGS_IRQ->irq0_pending_2 & 0xffffU};
    if (extra[0]) REGS_IRQ->irq0_disable_0 = extra[0];
    if (extra[1]) REGS_IRQ->irq0_disable_1 = extra[1];
    if (extra[2]) REGS_IRQ->irq0_disable_2 = extra[2];
#else
    u32 extra[3] = {REGS_IRQ->irq0_pending_0 & 0xffU, irq & ~known, REGS_IRQ->irq0_pending_2};
    if (extra[0]) REGS_IRQ->irq0_disable_0 = extra[0];
    if (extra[1]) REGS_IRQ->irq0_disable_1 = extra[1];
    if (extra[2]) REGS_IRQ->irq0_disable_2 = extra[2];
#endif
    /* Mask immediately; each newly observed source is logged once. */
    for (int i = 0; i < 3; i++) {
        u32 fresh = extra[i] & ~unknown_seen[i];
        unknown_seen[i] |= extra[i];
        if (fresh) printf("Masked unknown IRQ bank %d: %x\n", i, fresh);
    }
    if (irq & AUX_IRQ) uart_handle_irq();
    if (irq & DMA5_IRQ) handle_dma_irq();
    if (irq & SYS_TIMER_IRQ_3) handle_timer_3();
    if (irq & SYS_TIMER_IRQ_1) handle_timer_1();
}

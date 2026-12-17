#include "gpio.h"
#include "utils.h"
#include "peripherals/uart_aux.h"
#include "mini_uart.h"
#include "sche.h"
#include "irq.h"

#define TXD 14
#define RXD 15

#define UART_RX_BUF_SIZE 128U
#define UART_RX_BUF_MASK (UART_RX_BUF_SIZE - 1U)

static volatile char rx_buf[UART_RX_BUF_SIZE];
static volatile unsigned int rx_head = 0;
static volatile unsigned int rx_tail = 0;
static struct task_struct * volatile uart_rx_waiter = 0;

void uart_init(void) {
    gpio_pin_set_func(TXD, GFAlt5);
    gpio_pin_set_func(RXD, GFAlt5);

    gpio_pin_enable(TXD);
    gpio_pin_enable(RXD);

    REGS_AUX->enables = 1;
    REGS_AUX->mu_control = 0;
    REGS_AUX->mu_ier = 0;
    REGS_AUX->mu_lcr = 3;
    REGS_AUX->mu_mcr = 0;
    REGS_AUX->mu_iir = 0xC6; /* Xóa sạch RX/TX FIFO cũ */

#if RPI_VERSION == 3
    REGS_AUX->mu_baud_rate = 270; // = 115200 @ 250 Mhz
#endif

#if RPI_VERSION == 4
    REGS_AUX->mu_baud_rate = 541; // = 115200 @ 500 Mhz
#endif

    rx_head = 0;
    rx_tail = 0;
    uart_rx_waiter = 0;

    REGS_AUX->mu_ier = 1;     /* Chỉ bật ngắt nhận (RX); bit 0 trên BCM2711 */
    REGS_AUX->mu_control = 3;

    uart_send('\r');
    uart_send('\n');
    uart_send('\n');
}

void uart_send(char c) {
    while(!(REGS_AUX->mu_lsr & 0x20));

    REGS_AUX->mu_io = c;
}

void uart_handle_irq(void) {
    while (REGS_AUX->mu_lsr & 1) {
        char c = (char)(REGS_AUX->mu_io & 0xFF);
        unsigned int next = (rx_head + 1U) & UART_RX_BUF_MASK;
        if (next != rx_tail) {
            rx_buf[rx_head] = c;
            rx_head = next;
        }
    }

    struct task_struct *w = uart_rx_waiter;
    if (w && w->state == TASK_SLEEPING && w->sleep_reason == SLEEP_IO) {
        w->wake_time_ms = 0;
        w->sleep_reason = SLEEP_NONE;
        w->state = TASK_RUNNING;
        uart_rx_waiter = 0;
    }
}

void uart_cancel_waiter(struct task_struct *p) {
    unsigned long flags = irq_save();
    if (uart_rx_waiter == p) {
        uart_rx_waiter = 0;
    }
    irq_restore(flags);
}

char uart_recv(void) {
    while (1) {
        unsigned long flags = irq_save();
        if (rx_head != rx_tail) {
            char c = rx_buf[rx_tail];
            rx_tail = (rx_tail + 1U) & UART_RX_BUF_MASK;
            irq_restore(flags);
            return c;
        }

        if (uart_rx_waiter == 0) {
            uart_rx_waiter = current;
            current->wake_time_ms = ~0UL; /* Không để timer_tick đánh thức nhầm */
            current->sleep_reason = SLEEP_IO;
            current->state = TASK_SLEEPING;
            schedule();
            if (uart_rx_waiter == current) {
                uart_rx_waiter = 0;
            }
            current->sleep_reason = SLEEP_NONE;
            current->wake_time_ms = 0;
            irq_restore(flags);
        } else {
            /* Phòng trường hợp có task khác đang đợi UART: nhường CPU rồi thử lại */
            irq_restore(flags);
            schedule();
        }
    }
}

void uart_send_string(char *str) {
    while(*str) {
        if (*str == '\n') {
            uart_send('\r');
        }

        uart_send(*str);
        str++;
    }
}
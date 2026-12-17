#pragma once

struct task_struct;

void uart_init(void);
char uart_recv(void);
void uart_send(char c);
void uart_send_string(char *str);
void uart_handle_irq(void);
void uart_cancel_waiter(struct task_struct *p);
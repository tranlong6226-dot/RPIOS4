#pragma once

struct task_struct;
int dma_task_busy(const struct task_struct *task);
void handle_dma_irq(void);
void dma_run_test(void);

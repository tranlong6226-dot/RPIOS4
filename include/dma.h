#pragma once

struct task_struct;
int dma_task_busy(const struct task_struct *task);
void handle_dma_irq(void);
void dma_run_test(void);
#ifdef RPIOS_TEST
void dma_set_test_mode(unsigned int mode);
#endif

#pragma once

int dma_mem_copy(void *dst, const void *src, unsigned int len);
void handle_dma_irq(void);
void dma_run_test(void);
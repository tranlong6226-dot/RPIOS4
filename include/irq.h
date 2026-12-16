#pragma once

void irq_init_vectors();
void irq_enable();
void irq_disable();

void enable_interrupt_controller();

unsigned long irq_save(void);
void irq_restore(unsigned long flags);

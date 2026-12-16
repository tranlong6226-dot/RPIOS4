#include "panic.h"
#include "printf.h"
#include "irq.h"

void panic(const char *reason)
{
    irq_disable();
    printf("\nPANIC: %s\n", reason);
    for (;;) __asm__ volatile("wfe");
}

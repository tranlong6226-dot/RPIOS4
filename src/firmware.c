#include "firmware.h"
#include "peripherals/base.h"
#include "timer.h"
#include "mm.h"
#include "panic.h"

#define MAILBOX ((volatile unsigned int *)(PBASE + 0xb880))
static volatile unsigned int message[16] __attribute__((aligned(64)));
static unsigned int dma_channels;

void firmware_init(void)
{
    /* Property channel 8: ARM RAM and firmware-owned DMA channels.
     * Buffer is fixed BSS below 4 MiB; cache is disabled/Normal-NC. */
    const unsigned int request[] = {
        13 * 4, 0, 0x10005, 8, 0, 0, 0,
        0x60001, 4, 0, 0, 0, 0
    };
    for (unsigned int i = 0; i < 13; i++) message[i] = request[i];
    unsigned int address = (unsigned int)((unsigned long)message - VA_START) | 8;
    unsigned long start = timer_get_ticks();
    while (MAILBOX[14] & (1U << 31))
        if (timer_get_ticks() - start >= 100000) panic("Mailbox full timeout");
    __asm__ volatile("dsb sy" ::: "memory");
    MAILBOX[8] = address;
    for (;;) {
        if (timer_get_ticks() - start >= 100000) panic("Mailbox response timeout");
        if (!(MAILBOX[6] & (1U << 30)) && MAILBOX[0] == address) break;
    }
    __asm__ volatile("dsb sy" ::: "memory");
    if (message[1] != 0x80000000U || !(message[4] & 0x80000000U) || (message[4] & 0x7fffffffU) < 8 ||
        !(message[9] & 0x80000000U) || (message[9] & 0x7fffffffU) < 4) panic("Invalid firmware memory response");
    memory_init(message[5], message[6]);
    dma_channels = message[10];
}
unsigned int firmware_dma_channels(void) { return dma_channels; }

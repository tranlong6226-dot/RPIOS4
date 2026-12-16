#pragma once
#include "peripherals/base.h"

#define DMA_BASE            (PBASE + 0x00007000)
#define DMA_INT_STATUS_REG  (*(volatile unsigned int *)(DMA_BASE + 0xFE0))
#define DMA_ENABLE_REG      (*(volatile unsigned int *)(DMA_BASE + 0xFF0))

#define DMA_CHANNEL_REGS(ch) ((volatile struct dma_channel_regs *)(DMA_BASE + ((ch) * 0x100)))

// Control & Status (CS) flags
#define DMA_CS_RESET                        (1U << 31)
#define DMA_CS_ABORT                        (1U << 30)
#define DMA_CS_WAIT_FOR_OUTSTANDING_WRITES  (1U << 28)
#define DMA_CS_PANIC_PRIORITY(x)            (((x) & 0xFU) << 20)
#define DMA_CS_PRIORITY(x)                  (((x) & 0xFU) << 16)
#define DMA_CS_WAITING_WRITES               (1U << 6)
#define DMA_CS_ERROR                        (1U << 8)
#define DMA_CS_INT                          (1U << 2)
#define DMA_CS_END                          (1U << 1)
#define DMA_CS_ACTIVE                       (1U << 0)

// Transfer Information (TI) flags
#define DMA_TI_BURST_LENGTH(x)              (((x) & 0xFU) << 12)
#define DMA_TI_SRC_WIDTH_128                (1U << 9)
#define DMA_TI_SRC_INC                      (1U << 8)
#define DMA_TI_DEST_WIDTH_128               (1U << 5)
#define DMA_TI_DEST_INC                     (1U << 4)
#define DMA_TI_WAIT_RESP                    (1U << 3)
#define DMA_TI_INTEN                        (1U << 0)

// Control Block bắt buộc căn lề 32 byte
struct dma_control_block {
    unsigned int transfer_info;
    unsigned int source_address;
    unsigned int destination_address;
    unsigned int transfer_length;
    unsigned int mode_2d_stride;
    unsigned int next_block_address;
    unsigned int reserved[2];
} __attribute__((aligned(32)));

struct dma_channel_regs {
    unsigned int cs;
    unsigned int conblk_ad;
    unsigned int transfer_info, source_ad, dest_ad, txfr_len, stride, nextconbk, debug;
};
_Static_assert(__builtin_offsetof(struct dma_channel_regs, debug) == 0x20, "DMA debug offset");
#ifdef HOST_TEST
extern volatile struct dma_channel_regs host_dma_regs;
extern volatile unsigned int host_dma_enable;
#undef DMA_CHANNEL_REGS
#undef DMA_ENABLE_REG
#define DMA_CHANNEL_REGS(ch) (&host_dma_regs)
#define DMA_ENABLE_REG host_dma_enable
#endif

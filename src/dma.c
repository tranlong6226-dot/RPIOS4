#include "dma.h"
#include "peripherals/dma.h"
#include "peripherals/timer.h"
#include "mm.h"
#include "sche.h"
#include "irq.h"
#include "timer.h"
#include "printf.h"
#include "utils.h"

#ifndef TIMER_CLO
#define TIMER_CLO (PBASE + 0x00003004)
#endif

#define DMA_TEST_CHANNEL    5
#define DMA_BUF_SIZE        (64 * 1024)
#define DMA_TEST_ITERS      64

static unsigned char dma_src_buf[DMA_BUF_SIZE] __attribute__((aligned(4096)));
static unsigned char dma_dst_buf[DMA_BUF_SIZE] __attribute__((aligned(4096)));
static struct dma_control_block dma_cb __attribute__((aligned(32)));

// Biến trạng thái dùng chung giữa dma_mem_copy() và trình xử lý ngắt handle_dma_irq()
static volatile int dma_done = 0;
static volatile unsigned int dma_irq_status = 0;
static volatile unsigned int dma_irq_count = 0;
static struct task_struct * volatile dma_wait_task = 0;

static unsigned int va_to_bus_addr(const void *va) {
    unsigned long phys = (unsigned long)va - VA_START;
    return (unsigned int)((phys & 0x3FFFFFFFUL) | 0xC0000000UL);
}

static void dma_clean_dcache(const void *addr, unsigned long len) {
    unsigned long start = (unsigned long)addr & ~63UL;
    unsigned long end = (unsigned long)addr + len;
    for (unsigned long p = start; p < end; p += 64) {
        asm volatile("dc cvac, %0" :: "r"(p) : "memory");
    }
    asm volatile("dsb sy" ::: "memory");
}

static void dma_invalidate_dcache(void *addr, unsigned long len) {
    unsigned long start = (unsigned long)addr & ~63UL;
    unsigned long end = (unsigned long)addr + len;
    for (unsigned long p = start; p < end; p += 64) {
        asm volatile("dc civac, %0" :: "r"(p) : "memory");
    }
    asm volatile("dsb sy" ::: "memory");
}

// Trình xử lý ngắt phần cứng (chạy trong ngữ cảnh IRQ 21 khi DMA Channel 5 xong)
void handle_dma_irq(void) {
    volatile struct dma_channel_regs *regs = DMA_CHANNEL_REGS(DMA_TEST_CHANNEL);
    unsigned int status = regs->cs;

    // Xóa cờ ngắt và cờ hoàn tất trên thanh ghi phần cứng
    regs->cs = DMA_CS_INT | DMA_CS_END;

    dma_irq_status = status;
    dma_irq_count++;
    dma_done = 1;

    // Đánh thức tiến trình đang ngủ chờ DMA
    if (dma_wait_task && dma_wait_task->state == TASK_SLEEPING) {
        dma_wait_task->state = TASK_RUNNING;
        dma_wait_task = 0;
    }
}

int dma_mem_copy(void *dst, const void *src, unsigned int len) {
    volatile struct dma_channel_regs *regs = DMA_CHANNEL_REGS(DMA_TEST_CHANNEL);

    // 1. Bật và reset kênh DMA
    DMA_ENABLE_REG |= (1U << DMA_TEST_CHANNEL);
    regs->cs = DMA_CS_RESET;
    while (regs->cs & DMA_CS_RESET) {
        asm volatile("nop");
    }

    // 2. Điền Control Block — BẬT DMA_TI_INTEN để DMA bắn IRQ 21 khi xong
    dma_cb.transfer_info = DMA_TI_INTEN |
                           DMA_TI_WAIT_RESP |
                           DMA_TI_DEST_INC | DMA_TI_DEST_WIDTH_128 |
                           DMA_TI_SRC_INC  | DMA_TI_SRC_WIDTH_128  |
                           DMA_TI_BURST_LENGTH(4);
    dma_cb.source_address      = va_to_bus_addr(src);
    dma_cb.destination_address = va_to_bus_addr(dst);
    dma_cb.transfer_length     = len;
    dma_cb.mode_2d_stride      = 0;
    dma_cb.next_block_address  = 0;
    dma_cb.reserved[0]         = 0;
    dma_cb.reserved[1]         = 0;

    // 3. Đồng bộ D-Cache trước khi kích hoạt DMA
    dma_clean_dcache(&dma_cb, sizeof(dma_cb));
    dma_clean_dcache(src, len);
    dma_invalidate_dcache(dst, len);

    // 4. Khóa ngắt tạm thời để tránh lỗi Lost Wakeup khi chuyển sang TASK_SLEEPING
    irq_disable();
    dma_done = 0;
    dma_irq_status = 0;
    dma_wait_task = current;
    current->wake_time_ms = ~0ULL;   // Không để timer_tick đánh thức nhầm; chỉ IRQ DMA đánh thức
    current->state = TASK_SLEEPING;

    regs->cs = DMA_CS_END | DMA_CS_INT;
    regs->conblk_ad = va_to_bus_addr(&dma_cb);
    asm volatile("dsb sy" ::: "memory");

    regs->cs = DMA_CS_WAIT_FOR_OUTSTANDING_WRITES |
               DMA_CS_PRIORITY(8) |
               DMA_CS_PANIC_PRIORITY(8) |
               DMA_CS_ACTIVE;
    irq_enable();

    // 5. Nhường CPU hoàn toàn cho bộ lập lịch đến khi handle_dma_irq() đánh thức
    unsigned int t_wait = get32(TIMER_CLO);
    while (!dma_done) {
        if ((get32(TIMER_CLO) - t_wait) > 2000000U) { // Timeout an toàn 2 giây
            break;
        }
        schedule();
    }

    irq_disable();
    dma_wait_task = 0;
    current->state = TASK_RUNNING;
    irq_enable();

    // 6. Vô hiệu hóa Cache vùng đích để CPU đọc dữ liệu mới từ RAM
    dma_invalidate_dcache(dst, len);

    if (!dma_done || (dma_irq_status & DMA_CS_ERROR)) {
        return -1;
    }
    return 0;
}

static void cpu_copy_64(void *dst, const void *src, unsigned int len) {
    unsigned long *d = (unsigned long *)dst;
    const unsigned long *s = (const unsigned long *)src;
    unsigned int words = len / sizeof(unsigned long);
    for (unsigned int i = 0; i < words; i++) {
        d[i] = s[i];
    }
}

void dma_run_test(void) {
    printf("\033[1;36m[DMA-IRQ]\033[0m Benchmark: Copying %d KB (%d x %d KB) on Ch %d (IRQ 21)...\n",
           (DMA_BUF_SIZE * DMA_TEST_ITERS) / 1024,
           DMA_TEST_ITERS, DMA_BUF_SIZE / 1024, DMA_TEST_CHANNEL);

    for (unsigned int i = 0; i < DMA_BUF_SIZE; i++) {
        dma_src_buf[i] = (unsigned char)((i * 31 + 7) & 0xFF);
        dma_dst_buf[i] = 0;
    }

    // --- Test 1: CPU copy ---
    unsigned int t_start = get32(TIMER_CLO);
    for (int i = 0; i < DMA_TEST_ITERS; i++) {
        cpu_copy_64(dma_dst_buf, dma_src_buf, DMA_BUF_SIZE);
    }
    unsigned int cpu_us = get32(TIMER_CLO) - t_start;

    for (unsigned int i = 0; i < DMA_BUF_SIZE; i++) {
        dma_dst_buf[i] = 0;
    }

    // --- Test 2: Interrupt-driven DMA copy ---
    unsigned int irq_before = dma_irq_count;
    t_start = get32(TIMER_CLO);
    for (int i = 0; i < DMA_TEST_ITERS; i++) {
        if (dma_mem_copy(dma_dst_buf, dma_src_buf, DMA_BUF_SIZE) != 0) {
            printf("\033[1;31m[DMA-IRQ] Transfer ERROR or TIMEOUT (IRQs fired: %d)!\033[0m\n",
                   dma_irq_count - irq_before);
            return;
        }
    }
    unsigned int dma_us = get32(TIMER_CLO) - t_start;
    unsigned int irq_fired = dma_irq_count - irq_before;

    int mismatches = 0;
    for (unsigned int i = 0; i < DMA_BUF_SIZE; i++) {
        if (dma_dst_buf[i] != dma_src_buf[i]) {
            mismatches++;
        }
    }

    printf("  CPU copy (64-bit) : %d us\n", cpu_us);
    printf("  DMA copy (IRQ 21) : %d us", dma_us);
    if (dma_us > 0) {
        unsigned int x10 = (cpu_us * 10) / dma_us;
        printf(" (\033[1;32m%d.%dx faster\033[0m)\n", x10 / 10, x10 % 10);
    } else {
        printf("\n");
    }
    printf("  Hardware IRQs     : \033[1;33m%d\033[0m / %d transfers (TASK_SLEEPING -> Woken by IRQ)\n",
           irq_fired, DMA_TEST_ITERS);
    if (mismatches == 0) {
        printf("  Data integrity    : \033[1;32mPASS\033[0m (%d bytes verified)\n", DMA_BUF_SIZE);
    } else {
        printf("  Data integrity    : \033[1;31mFAIL\033[0m (%d mismatches)\n", mismatches);
    }
}
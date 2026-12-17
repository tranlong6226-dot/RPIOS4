#include "dma.h"
#include "peripherals/dma.h"
#include "peripherals/timer.h"
#include "mm.h"
#include "sche.h"
#include "irq.h"
#include "timer.h"
#include "printf.h"
#include "utils.h"
#include "firmware.h"
#include "barrier.h"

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
static struct task_struct * volatile dma_owner = 0;
static int dma_offline;
static volatile int request_active;
#ifdef RPIOS_TEST
static unsigned int test_mode;
void dma_set_test_mode(unsigned int mode) { test_mode = mode; }
#endif
#ifdef HOST_TEST
extern unsigned int host_dma_read_cs(void);
extern void host_dma_write_cs(unsigned int value);
extern void host_dma_started(void *dst, const void *src, unsigned int len);
#endif
static unsigned int read_cs(volatile struct dma_channel_regs *regs) {
#ifdef HOST_TEST
    (void)regs;
    return host_dma_read_cs();
#else
    return regs->cs;
#endif
}
static void write_cs(volatile struct dma_channel_regs *regs, unsigned int value) {
#ifdef HOST_TEST
    (void)regs;
    host_dma_write_cs(value);
#else
    regs->cs = value;
    __asm__ volatile("dsb sy" ::: "memory");
#endif
}
static void acknowledge(volatile struct dma_channel_regs *regs, unsigned int status) {
    unsigned int rw = status & (DMA_CS_ACTIVE | DMA_CS_WAIT_FOR_OUTSTANDING_WRITES |
        DMA_CS_PRIORITY(15) | DMA_CS_PANIC_PRIORITY(15) | (1U << 29));
    write_cs(regs, rw | (status & (DMA_CS_INT | DMA_CS_END)));
}

int dma_task_busy(const struct task_struct *task) { return dma_owner == task; }

/* Only fixed BSS buffers are used. If reset fails, quarantine the channel
   and these buffers until reboot; never reuse them for another transfer. */
static int dma_reset_channel(volatile struct dma_channel_regs *regs) {
    unsigned int status = read_cs(regs);
    /* Never reset a channel with in-flight traffic. A timeout with uncertain
     * reads/writes quarantines fixed BSS buffers until reboot. */
    if ((status & (DMA_CS_ACTIVE | DMA_CS_WAITING_WRITES)) || (regs->debug & 0xf0U) ||
        regs->conblk_ad != 0 || regs->txfr_len != 0) {
        dma_offline = 1;
        return -1;
    }
#ifdef RPIOS_TEST
    if (test_mode & 8) { dma_offline = 1; return -1; }
#endif
    write_cs(regs, DMA_CS_RESET);
    unsigned int start = get32(TIMER_CLO);
    do {
        status = read_cs(regs);
        if (!(status & (DMA_CS_ACTIVE | DMA_CS_WAITING_WRITES | DMA_CS_ERROR)) &&
            regs->conblk_ad == 0 && regs->txfr_len == 0 && !(regs->debug & 0xf7U)) {
            acknowledge(regs, status);
            return 0;
        }
    } while (get32(TIMER_CLO) - start < 100000U);
    dma_offline = 1;
    return -1;
}

static unsigned int va_to_bus_addr(const void *va) {
    unsigned long phys = (unsigned long)va - VA_START;
    return (unsigned int)((phys & 0x3FFFFFFFUL) | 0xC0000000UL);
}

static void dma_clean_dcache(const void *addr, unsigned long len) {
#ifndef HOST_TEST
    unsigned long start = (unsigned long)addr & ~63UL;
    unsigned long end = (unsigned long)addr + len;
    for (unsigned long p = start; p < end; p += 64) {
        asm volatile("dc cvac, %0" :: "r"(p) : "memory");
    }
    asm volatile("dsb sy" ::: "memory");
#else
    (void)addr; (void)len;
#endif
}

static void dma_invalidate_dcache(void *addr, unsigned long len) {
#ifndef HOST_TEST
    unsigned long start = (unsigned long)addr & ~63UL;
    unsigned long end = (unsigned long)addr + len;
    for (unsigned long p = start; p < end; p += 64) {
        asm volatile("dc civac, %0" :: "r"(p) : "memory");
    }
    asm volatile("dsb sy" ::: "memory");
#else
    (void)addr; (void)len;
#endif
}

// Trình xử lý ngắt phần cứng (chạy trong ngữ cảnh IRQ 21 khi DMA Channel 5 xong)
void handle_dma_irq(void) {
    volatile struct dma_channel_regs *regs = DMA_CHANNEL_REGS(DMA_TEST_CHANNEL);
    unsigned int status = read_cs(regs);
    acknowledge(regs, status);
    if (!request_active || !dma_wait_task ||
        !(status & (DMA_CS_END | DMA_CS_ERROR))) return;
#ifdef RPIOS_TEST
    if (test_mode & 1) return; /* ACK hardware but suppress notification. */
    if (test_mode & 2) status |= DMA_CS_ERROR;
#endif
    dma_irq_status = status;
    dma_irq_count++;
    dma_done = 1;
    request_active = 0;
    if (dma_wait_task->state == TASK_SLEEPING) {
        dma_wait_task->wake_time_ms = 0;
        dma_wait_task->sleep_reason = SLEEP_NONE;
        dma_wait_task->state = TASK_RUNNING;
  }
}

static int dma_mem_copy(void *dst, const void *src, unsigned int len) {
    volatile struct dma_channel_regs *regs = DMA_CHANNEL_REGS(DMA_TEST_CHANNEL);

    // 1. Bật và reset kênh DMA
    DMA_ENABLE_REG |= (1U << DMA_TEST_CHANNEL);
    if (dma_reset_channel(regs)) return -1;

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
    unsigned long flags = irq_save();
    dma_done = 0;
    dma_irq_status = 0;
    dma_wait_task = current;
    current->wake_time_ms = timer_get_uptime_ms() + 2000UL;
    current->sleep_reason = SLEEP_DMA;
    current->state = TASK_SLEEPING;

    acknowledge(regs, read_cs(regs));
    regs->conblk_ad = va_to_bus_addr(&dma_cb);
    memory_barrier();
    request_active = 1;

    write_cs(regs, DMA_CS_WAIT_FOR_OUTSTANDING_WRITES |
               DMA_CS_PRIORITY(8) |
               DMA_CS_PANIC_PRIORITY(8) |
               DMA_CS_ACTIVE);
#ifdef HOST_TEST
    host_dma_started(dst, src, len);
#endif
    /* Scheduler atomically switches away with IRQ masked. Timer or DMA IRQ
       makes the task runnable; the resumed task still has IRQ masked. */
    schedule();
    int ok = dma_done && (dma_irq_status & DMA_CS_END) &&
             !(dma_irq_status & (DMA_CS_ERROR | DMA_CS_ACTIVE));
    request_active = 0;
    dma_wait_task = 0;
    current->sleep_reason = SLEEP_NONE;
    current->state = TASK_RUNNING;
    current->wake_time_ms = 0;
    if (!ok) dma_reset_channel(regs);
    irq_restore(flags);
    if (!ok) return -1;
    dma_invalidate_dcache(dst, len);
#ifdef RPIOS_TEST
    if (test_mode & 4) ((unsigned char *)dst)[0] ^= 1;
#endif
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
    unsigned long flags = irq_save();
    if (dma_owner || dma_offline || !(firmware_dma_channels() & (1U << DMA_TEST_CHANNEL))) {
        irq_restore(flags);
        printf("DMA unavailable (busy or offline).\n");
        return;
    }
    dma_owner = current;
    irq_restore(flags);
    printf("\033[1;36m[DMA-IRQ]\033[0m Benchmark: Copying %d KB (%d x %d KB) on Ch %d (IRQ 21)...\n",
           (DMA_BUF_SIZE * DMA_TEST_ITERS) / 1024,
           DMA_TEST_ITERS, DMA_BUF_SIZE / 1024, DMA_TEST_CHANNEL);

    unsigned long cpu_us = 0, dma_us = 0, cpu_active_us = 0, dma_active_us = 0;
    int mismatches = 0;
    for (int i = 0; i < DMA_TEST_ITERS; i++) {
        for (unsigned int j = 0; j < DMA_BUF_SIZE; j++) {
            dma_src_buf[j] = (unsigned char)(j * 31 + i + 7);
            dma_dst_buf[j] = (unsigned char)~dma_src_buf[j];
        }
        unsigned long active_start = task_cpu_time_us();
        unsigned int start = get32(TIMER_CLO);
        cpu_copy_64(dma_dst_buf, dma_src_buf, DMA_BUF_SIZE);
        cpu_us += get32(TIMER_CLO) - start;
        cpu_active_us += task_cpu_time_us() - active_start;
        for (unsigned int j = 0; j < DMA_BUF_SIZE; j++)
            if (dma_dst_buf[j] != dma_src_buf[j]) mismatches++;
    }
    unsigned int irq_before = dma_irq_count;
    for (int i = 0; i < DMA_TEST_ITERS; i++) {
        for (unsigned int j = 0; j < DMA_BUF_SIZE; j++) {
            dma_src_buf[j] = (unsigned char)(j * 31 + i + 7);
            dma_dst_buf[j] = (unsigned char)~dma_src_buf[j];
        }
        unsigned long active_start = task_cpu_time_us();
        unsigned int start = get32(TIMER_CLO);
        if (dma_mem_copy(dma_dst_buf, dma_src_buf, DMA_BUF_SIZE)) {
            printf("[DMA-IRQ] Transfer ERROR or TIMEOUT (IRQs fired: %d)!\n",
                   dma_irq_count - irq_before);
            goto out;
        }
        dma_us += get32(TIMER_CLO) - start;
        dma_active_us += task_cpu_time_us() - active_start;
        for (unsigned int j = 0; j < DMA_BUF_SIZE; j++)
            if (dma_dst_buf[j] != dma_src_buf[j]) mismatches++;
    }
    unsigned int irq_fired = dma_irq_count - irq_before;

    printf("  CPU elapsed / task CPU: %lu / %lu us\n", cpu_us, cpu_active_us);
    printf("  DMA elapsed / task CPU: %lu / %lu us\n", dma_us, dma_active_us);
    printf("  Task CPU includes IRQ time on the task; excludes sleeping/preemption.\n");
    printf("  Hardware IRQs     : \033[1;33m%d\033[0m / %d transfers (TASK_SLEEPING -> Woken by IRQ)\n",
           irq_fired, DMA_TEST_ITERS);
    if (mismatches == 0) {
        printf("  Data integrity    : \033[1;32mPASS\033[0m (%d bytes verified across CPU + DMA)\n", 2 * DMA_BUF_SIZE * DMA_TEST_ITERS);
    } else {
        printf("  Data integrity    : \033[1;31mFAIL\033[0m (%d mismatches)\n", mismatches);
    }
out:
    flags = irq_save();
    dma_owner = 0;
    irq_restore(flags);
}

#ifdef HOST_TEST
int host_dma_transfer(void *dst, const void *src, unsigned int len) { return dma_mem_copy(dst, src, len); }
int host_dma_offline(void) { return dma_offline; }
void host_dma_clear_state(void) {
    dma_offline = 0; request_active = 0; dma_wait_task = 0; dma_owner = 0;
}
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif
#include "sche.h"
#include "mm.h"

static struct task_struct idle;
struct task_struct *current = &idle;
struct task_struct *task[NR_TASKS] = { &idle };
int nr_tasks=1;
char user_begin[1], user_ro_begin[1], user_rw_begin[1], user_file_end[1];
static uint64_t irq_state = 128;
uint64_t irq_save(void) { uint64_t old=irq_state;irq_state=128;return old; }
void irq_restore(uint64_t value) { irq_state=value; }
void memzero(uint64_t p, uint64_t n) { unsigned char *b=(void *)(uintptr_t)p;while(n--) *b++=0; }
void set_pgd(uint64_t p) { (void)p; }
void preempt_disable(void) { current->preempt_count++; }
void preempt_enable(void) { if(current->preempt_count<=0) abort();current->preempt_count--; }
void task_stack_init(struct task_struct *p) { (void)p; }
void ret_from_fork(void) {}
void tfp_printf(char *fmt, ...) { (void)fmt; }
__attribute__((noreturn)) void panic(const char *why) { fprintf(stderr,"FAIL: %s\n",why);exit(1); }
void kernel_run_tests(void);
int main(void) {
    void *address=(void *)(uintptr_t)(VA_START+LOW_MEMORY);
    unsigned int size=16*1024*1024;
#ifdef _WIN32
    void *p=VirtualAlloc(address,size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
#else
    void *p=mmap(address,size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
#endif
    if(p!=address) { fprintf(stderr,"Cannot reserve test direct map\n");return 1; }
    memory_init(0,LOW_MEMORY+size);
    kernel_run_tests();
    puts("PASS: production allocator/mapping rollback, metadata limits, generations, usercopy (portable 64-bit model)");
    return 0;
}

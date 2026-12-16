#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>
#include <setjmp.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif
#include "sche.h"
#include "sync.h"
#include "ramfs.h"
#include "shell_parse.h"
#include "dma.h"
#include "sys.h"
#include "peripherals/dma.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } checks++; } while (0)
static unsigned int checks;
static struct task_struct a, b;
struct task_struct *current = &a;
struct task_struct *task[NR_TASKS];
static unsigned long irq_state, clock_us;
static unsigned char *pool;
static unsigned char allocated[64];
static int fail_alloc;
static unsigned int live_pages;
static void (*schedule_action)(void);
static mutex_t m;
static semaphore_t sem;
volatile struct dma_channel_regs host_dma_regs;
volatile unsigned int host_dma_enable;
static void *dma_dst;
static const void *dma_src;
static unsigned int dma_len;
static int dma_missing, dma_stuck, reset_stuck, contend;
static unsigned int fake_cs;
static int transfers, corrupt_iteration, integrity_pass, integrity_fail;
static unsigned char *user_area;
static unsigned int literal_formats;
int host_dma_transfer(void *, const void *, unsigned int);
int host_dma_offline(void);
void host_dma_clear_state(void);

unsigned long irq_save(void) { unsigned long old=irq_state; irq_state=1; return old; }
void irq_restore(unsigned long flags) { irq_state=flags; }
void irq_disable(void) { irq_state=1; }
void irq_enable(void) { irq_state=0; }
void spin_lock_raw(volatile unsigned int *lock) { CHECK(irq_state && !*lock); *lock=1; }
void spin_unlock_raw(volatile unsigned int *lock) { CHECK(irq_state && *lock); *lock=0; }
void preempt_disable(void) { current->preempt_count++; }
void preempt_enable(void) { CHECK(current->preempt_count>0); current->preempt_count--; }
unsigned long get_free_page(void) {
    if (fail_alloc) return 0;
    for (unsigned int i=0;i<64;i++) if (!allocated[i]) {
        allocated[i]=1; live_pages++;
        memset(pool+i*4096,0,4096);
        return (unsigned long)(uintptr_t)(pool+i*4096);
    }
    return 0;
}
void free_page(unsigned long page) {
    unsigned long index=(page-(unsigned long)(uintptr_t)pool)/4096;
    CHECK(index<64 && allocated[index]); allocated[index]=0; live_pages--;
}
void memory_set_owner(unsigned long p,const struct task_struct *owner) { (void)p;(void)owner; }
int memory_free_owned(unsigned long p,unsigned int g,const struct task_struct *owner) { (void)g;(void)owner;free_page(p);return 0; }
unsigned int memory_page_generation(unsigned long p) { (void)p; return 0; }
int memory_free_checked(unsigned long p,unsigned int g) { (void)g; free_page(p); return 0; }
void tfp_printf(char *fmt, ...) {
    if (!strcmp(fmt,"%s")) literal_formats++;
    if (strstr(fmt,"Data integrity")) {
        if (strstr(fmt,"PASS")) integrity_pass++;
        if (strstr(fmt,"FAIL")) integrity_fail++;
    }
}
static int user_range(const void *p,unsigned long n) {
    uintptr_t address=(uintptr_t)p,begin=(uintptr_t)user_area;
    return user_area && address>=begin && address<=begin+8192 && n<=begin+8192-address;
}
int copy_from_user(void *dst,const void *src,unsigned long n) {
    if(!user_range(src,n)) return -1;
    memcpy(dst,src,n);
    return 0;
}
int copy_to_user(void *dst,const void *src,unsigned long n) {
    if(!user_range(dst,n)) return -1;
    memcpy(dst,src,n);
    return 0;
}
int copy_string_from_user(char *dst,const char *src,unsigned long cap) {
    for(unsigned long i=0;i<cap;i++) {
        if(!user_range(src+i,1)) return -1;
        dst[i]=src[i];if(!dst[i]) return 0;
    }
    return -1;
}
int copy_process(unsigned long flags,unsigned long fn,unsigned long arg,unsigned long stack) {
    (void)flags;(void)fn;(void)arg;(void)stack;return -1;
}
char uart_recv(void) { return 'x'; }
void print_task_info(void) {}
void print_mem_info(void) {}
int kill_process(int pid) { (void)pid;return -1; }
void sleep_process(unsigned long ms) { (void)ms; }
int stop_process(int pid) { (void)pid;return -1; }
int cont_process(int pid) { (void)pid;return -1; }
void kernel_regression(void) {}
__attribute__((noreturn)) void panic(const char *why) { fprintf(stderr,"Unexpected panic: %s\n",why); exit(1); }
void schedule(void) { CHECK(irq_state==1 && schedule_action); schedule_action(); }
void exit_process(void) { abort(); }
int copy_kernel_pair(unsigned long f1,unsigned long x,unsigned long f2,unsigned long y) {
    (void)f1;(void)x;(void)f2;(void)y; return -1;
}
unsigned int get32(unsigned long address) { (void)address; clock_us+=10000; return (unsigned int)clock_us; }
unsigned long timer_get_uptime_ms(void) { return clock_us/1000; }
unsigned long long timer_get_ticks(void) { return clock_us; }
unsigned long task_cpu_time_us(void) { return clock_us; }
unsigned int firmware_dma_channels(void) { return 1U<<5; }
unsigned int host_dma_read_cs(void) { return fake_cs; }
void host_dma_write_cs(unsigned int value) {
    if (value & DMA_CS_RESET) {
        if (reset_stuck) { host_dma_regs.conblk_ad=1; return; }
        fake_cs=0; host_dma_regs.conblk_ad=0; host_dma_regs.txfr_len=0; host_dma_regs.debug=0;
    } else {
        fake_cs &= ~(value & (DMA_CS_END|DMA_CS_INT));
        fake_cs=(fake_cs & (DMA_CS_END|DMA_CS_INT|DMA_CS_ERROR)) |
            (value & ~(DMA_CS_END|DMA_CS_INT|DMA_CS_ERROR));
    }
}
void host_dma_started(void *dst,const void *src,unsigned int len) { dma_dst=dst;dma_src=src;dma_len=len; }
static void dma_complete(void) {
    if (contend) {
        struct task_struct *owner=current;
        CHECK(dma_task_busy(owner));
        current=&b;dma_run_test();current=owner;
        CHECK(dma_task_busy(owner));
    }
    if (!dma_missing) {
        memcpy(dma_dst,dma_src,dma_len);
        if (++transfers == corrupt_iteration) ((unsigned char *)dma_dst)[0] ^= 1;
        fake_cs=DMA_CS_END|DMA_CS_INT;
        host_dma_regs.conblk_ad=0;host_dma_regs.txfr_len=0;
        handle_dma_irq();
    }
    if (current->state==TASK_SLEEPING) {
        clock_us+=2000000;
        current->state=TASK_RUNNING;current->wake_time_ms=0;
    }
    if (dma_stuck) fake_cs=DMA_CS_ACTIVE;
}
static void unlock_owner(void) {
    struct task_struct *waiter=current;
    CHECK(m.queue.count==1 && waiter->sync_refs==1 && waiter->state==TASK_SLEEPING);
    current=&a;mutex_unlock(&m);current=waiter;
}
static void signal_owner(void) {
    struct task_struct *waiter=current;
    CHECK(sem.queue.count==1 && waiter->sync_refs==1);
    current=&a;sem_signal(&sem);current=waiter;
}
static void test_parse(void) {
    unsigned long result=99;
    CHECK(u_parse_unsigned("0",0,&result)==0 && result==0);
    CHECK(u_parse_unsigned("2147483647",2147483647UL,&result)==0);
    CHECK(u_parse_unsigned("2147483648",2147483647UL,&result)<0);
    CHECK(u_parse_unsigned("999999999999999999999999999999999999",~0UL,&result)<0);
    CHECK(u_parse_unsigned("-1",~0UL,&result)<0 && u_parse_unsigned("12a",~0UL,&result)<0);
    CHECK(u_parse_unsigned("",~0UL,&result)<0 && u_parse_unsigned("+1",~0UL,&result)<0);
    char line[]="a b c", *argv[2]; CHECK(u_parse_args(line,argv,2)<0);
    char spaces[]="  a\tb  "; CHECK(u_parse_args(spaces,argv,2)==2 && !strcmp(argv[1],"b"));
}
static void test_fs(void) {
    ramfs_init();
    unsigned int before=live_pages;
    CHECK(ramfs_create("")<0 && ramfs_create(0)<0);
    CHECK(ramfs_create("abcdefghijklmnopqrstuvwxyz123456")<0 && live_pages==before);
    CHECK(ramfs_create("abcdefghijklmnopqrstuvwxyz12345")==0);
    CHECK(ramfs_delete("abcdefghijklmnopqrstuvwxyz12345")==0 && live_pages==before);
    static char data[4096],output[4096];
    for(int i=0;i<4096;i++) data[i]='A'+i%26;
    CHECK(ramfs_write("empty",data,0)==0);
    CHECK(ramfs_read("empty",output,2)==0 && output[0]==0);
    CHECK(ramfs_write("empty",data,1)==1 && ramfs_read("empty",output,2)==1 && output[0]==data[0]);
    CHECK(ramfs_delete("empty")==0 && live_pages==before);
    CHECK(ramfs_write("long",data,4095)==4095);
    CHECK(ramfs_write("long",data,4096)<0 && ramfs_write("long",data,-1)<0);
    int offset=0,n;
    do { n=ramfs_read_at("long",output+offset,512,(unsigned long)offset); CHECK(n>=0); offset+=n; } while(n);
    CHECK(offset==4095 && !memcmp(data,output,4095));
    CHECK(ramfs_read_at("long",output,2,~0UL)==0 && output[0]==0);
    CHECK(ramfs_read_at("long",output,1,0)<0 && ramfs_read("long",output,1)==0);
    CHECK(ramfs_delete("long")==0 && live_pages==before);
    fail_alloc=1;CHECK(ramfs_write("oom",data,5)<0 && live_pages==before);fail_alloc=0;
    CHECK(ramfs_read("oom",output,20)<0);
    for(int i=0;i<31;i++) { char name[20];sprintf(name,"slot%d",i);CHECK(ramfs_create(name)==0); }
    CHECK(ramfs_create("full")<0);
    for(int i=0;i<31;i++) { char name[20];sprintf(name,"slot%d",i);CHECK(ramfs_delete(name)==0); }
    CHECK(live_pages==before && !current->preempt_count);
}
static void test_sync(void) {
    current=&a;irq_state=1;mutex_init(&m);mutex_lock(&m);
    CHECK(irq_state==1 && a.sync_refs==1);mutex_unlock(&m);CHECK(!a.sync_refs && irq_state==1);
    irq_state=0;mutex_lock(&m);current=&b;schedule_action=unlock_owner;mutex_lock(&m);
    CHECK(m.owner==&b && b.sync_refs==1 && !a.sync_refs && irq_state==0 && !m.queue.count);
    mutex_unlock(&m);CHECK(!m.locked && !b.sync_refs);
    sem_init(&sem,0);schedule_action=signal_owner;sem_wait(&sem);
    CHECK(!sem.count && !sem.queue.count && !b.sync_refs && !irq_state);
    sem_signal(&sem);sem_wait(&sem);CHECK(!sem.count);
    /* Missing workers must never cause either demo to block. */
    schedule_action=0;sync_run_test();prodcons_run_test();sync_run_test();CHECK(!b.sync_refs);
}
static void test_syscalls(void) {
    current=&a;
    unsigned long first=get_free_page(),second=get_free_page();
    CHECK(second==first+4096);
    user_area=(void *)(uintptr_t)first;
    char *name=(char *)user_area,*payload=(char *)user_area+64,*output=(char *)user_area+4096;
    strcpy(name,"user.txt");strcpy(payload,"%x %x %s");
    unsigned int formats=literal_formats,before=live_pages;
    CHECK(sys_write(payload)==0 && literal_formats==formats+1);
    CHECK(sys_write((char *)(uintptr_t)0xffff0000)<0);
    CHECK(sys_fs_create((char *)(uintptr_t)0xdeadbeef)==-14);
    CHECK(sys_fs_write(name,(char *)(uintptr_t)0xdeadbeef,3)==-14 && live_pages==before);
    CHECK(sys_fs_write(name,payload,8)==8);
    CHECK(sys_fs_read_at(name,output,512,0)==8 && !memcmp(output,payload,8));
    CHECK(sys_fs_read_at(name,(char *)(uintptr_t)0xdeadbeef,512,0)==-14);
    CHECK(sys_fs_write(name,payload,4096)<0);
    CHECK(sys_fs_read(name,output,512)==8 && !memcmp(output,payload,8));
    CHECK(sys_fs_read(name,output,1)==0 && !output[0]);
    CHECK(sys_fs_delete(name)==0 && live_pages==before);
    free_page(first);free_page(second);user_area=0;
    CHECK(!a.preempt_count);
}
static void reset_dma(void) {
    host_dma_clear_state();dma_set_test_mode(0);memset((void *)&host_dma_regs,0,sizeof(host_dma_regs));
    fake_cs=0;dma_missing=0;dma_stuck=0;reset_stuck=0;contend=0;transfers=0;corrupt_iteration=0;integrity_pass=integrity_fail=0;current=&a;schedule_action=dma_complete;irq_state=0;
}
static void test_dma(void) {
    unsigned char src[128],dst[128];memset(src,0x69,sizeof(src));
    reset_dma();CHECK(host_dma_transfer(dst,src,sizeof(src))==0 && !memcmp(src,dst,sizeof(src)) && !irq_state);
    fake_cs=DMA_CS_INT|DMA_CS_END;handle_dma_irq(); /* stale IRQ with no request */
    CHECK(host_dma_transfer(dst,src,sizeof(src))==0);
    reset_dma();dma_set_test_mode(1);CHECK(host_dma_transfer(dst,src,sizeof(src))<0 && !host_dma_offline());
    reset_dma();dma_set_test_mode(2);CHECK(host_dma_transfer(dst,src,sizeof(src))<0);
    reset_dma();dma_set_test_mode(4);CHECK(host_dma_transfer(dst,src,sizeof(src))==0 && dst[0]!=src[0]);
    reset_dma();dma_missing=1;dma_stuck=1;CHECK(host_dma_transfer(dst,src,sizeof(src))<0 && host_dma_offline());
    reset_dma();reset_stuck=1;CHECK(host_dma_transfer(dst,src,sizeof(src))<0 && host_dma_offline());
    reset_dma();host_dma_regs.debug=0x10;CHECK(host_dma_transfer(dst,src,sizeof(src))<0 && host_dma_offline());
    reset_dma();corrupt_iteration=12;dma_run_test();
    CHECK(transfers==64 && integrity_fail==1 && integrity_pass==0);
    reset_dma();contend=1;dma_run_test();CHECK(transfers==64 && integrity_pass==1 && !integrity_fail);
    CHECK(!irq_state && !a.sync_refs && !b.sync_refs);
}
int main(void) {
#ifdef _WIN32
    pool=VirtualAlloc((void *)(uintptr_t)0x20000000,64*4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
#else
    pool=mmap((void *)0x20000000,64*4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(pool==MAP_FAILED) pool=0;
#endif
    CHECK(pool!=0);
    test_parse();test_fs();test_sync();test_syscalls();test_dma();
    printf("PASS: %u checks across production parser, RamFS, syscall staging, mutex/semaphore, DMA (host mocks)\n",checks);
    return 0;
}

#pragma once



#ifndef VA_START
#define VA_START            0xffff000000000000UL
#endif

#define PHYS_MEMORY_SIZE    0x100000000

#define PAGE_MASK           0xfffffffffffff000
#define PAGE_SHIFT          12
#define TABLE_SHIFT         9
#define SECTION_SHIFT       (PAGE_SHIFT + TABLE_SHIFT)

#define PAGE_SIZE           (1 << PAGE_SHIFT)
#define SECTION_SIZE        (1 << SECTION_SHIFT)

#define LOW_MEMORY          (2 * SECTION_SIZE)
#define HIGH_MEMORY         0x3F000000

#define PAGING_MEMORY       (HIGH_MEMORY - LOW_MEMORY)
#define PAGING_PAGES        (PAGING_MEMORY / PAGE_SIZE)

#define PTRS_PER_TABLE      (1 << TABLE_SHIFT)

#define PGD_SHIFT           (PAGE_SHIFT + 3 * TABLE_SHIFT)
#define PUD_SHIFT           (PAGE_SHIFT + 2 * TABLE_SHIFT)
#define PMD_SHIFT           (PAGE_SHIFT + TABLE_SHIFT)

#define PG_DIR_SIZE         (6 * PAGE_SIZE)

#ifndef __ASSEMBLER__

struct task_struct;

unsigned long get_free_page();
void free_page(unsigned long p);
void memzero(unsigned long src, unsigned long n);
void *memcpy(void *dst, const void *src, unsigned long n);
void *memset(void *dst, int c, unsigned long n);
void set_pgd(unsigned long pgd);

unsigned long allocate_kernel_page();
unsigned long allocate_user_page(struct task_struct *task, unsigned long va);
unsigned long allocate_user_page_flags(struct task_struct *task, unsigned long va, unsigned long permissions);
int map_page(struct task_struct *task, unsigned long va, unsigned long page);
int map_page_flags(struct task_struct *task, unsigned long va, unsigned long page, unsigned long permissions);
void destroy_address_space(struct task_struct *task);
int copy_from_user(void *dst, const void *src, unsigned long n);
int copy_to_user(void *dst, const void *src, unsigned long n);
int copy_string_from_user(char *dst, const char *src, unsigned long cap);
int do_mem_abort(unsigned long addr, unsigned long esr);
int copy_virt_memory(struct task_struct *dst);
void print_mem_info(void);
void memory_init(unsigned long base, unsigned long size);
unsigned long memory_used_pages(void);
unsigned int memory_page_generation(unsigned long page);
int memory_free_checked(unsigned long page, unsigned int generation);
void memory_set_owner(unsigned long page, const struct task_struct *owner);
int memory_free_owned(unsigned long page, unsigned int generation, const struct task_struct *owner);
#ifdef RPIOS_TEST
void memory_fail_after(long count);
#endif



#endif

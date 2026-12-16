#include "mm.h"
#include "mmu.h"
#include "sche.h"
#include "printf.h"
#include "irq.h"
#include "barrier.h"
#include "panic.h"


static unsigned char mem_map[PAGING_PAGES];
static unsigned long usable_pages;
static unsigned long used_pages;
#ifdef RPIOS_TEST
static unsigned int page_generation[PAGING_PAGES];
static unsigned int page_owner[PAGING_PAGES];
static unsigned int owner_tag(const struct task_struct *owner) {
    return owner ? (unsigned int)(((unsigned long)owner - VA_START) >> 3) : ~0U;
}
static long fail_after = -1;
void memory_fail_after(long count) { fail_after = count; }
#endif

void memory_init(unsigned long base, unsigned long size) {
    if (base > LOW_MEMORY || size <= LOW_MEMORY - base) panic("No usable ARM RAM");
    unsigned long end = base + size;
    if (end < base) panic("ARM RAM overflow");
    if (end > HIGH_MEMORY) end = HIGH_MEMORY;
    usable_pages = (end - LOW_MEMORY) / PAGE_SIZE;
    used_pages = 0;
}
unsigned long memory_used_pages(void) {
    unsigned long flags = irq_save();
    unsigned long result = used_pages;
    irq_restore(flags);
    return result;
}
unsigned int memory_page_generation(unsigned long page) {
#ifdef RPIOS_TEST
    if (page >= VA_START) page -= VA_START;
    if (page < LOW_MEMORY || page >= LOW_MEMORY + usable_pages * PAGE_SIZE) return 0;
    return page_generation[(page - LOW_MEMORY) / PAGE_SIZE];
#else
    (void)page;
    return 0;
#endif
}
void memory_set_owner(unsigned long p, const struct task_struct *owner) {
#ifdef RPIOS_TEST
    if (p >= VA_START) p -= VA_START;
    unsigned long flags = irq_save();
    if (p < LOW_MEMORY || p >= LOW_MEMORY + usable_pages * PAGE_SIZE || (p & (PAGE_SIZE - 1))) panic("Invalid page owner assignment");
    page_owner[(p - LOW_MEMORY) / PAGE_SIZE] = owner_tag(owner);
    irq_restore(flags);
#else
    (void)p; (void)owner;
#endif
}
int memory_free_owned(unsigned long p, unsigned int generation, const struct task_struct *owner) {
    unsigned long flags = irq_save();
#ifdef RPIOS_TEST
    unsigned long pa = p >= VA_START ? p - VA_START : p;
    if (pa < LOW_MEMORY || pa >= LOW_MEMORY + usable_pages * PAGE_SIZE ||
        (pa & (PAGE_SIZE - 1)) || page_owner[(pa - LOW_MEMORY)/PAGE_SIZE] != owner_tag(owner)) {
        irq_restore(flags); return -1;
    }
#else
    (void)owner;
#endif
    int result = memory_free_checked(p, generation);
    irq_restore(flags);
    return result;
}
unsigned long get_free_page(void) {
    unsigned long flags = irq_save();
#ifdef RPIOS_TEST
    if (fail_after == 0) { irq_restore(flags); return 0; }
    if (fail_after > 0) fail_after--;
#endif
    for (unsigned long i = 0; i < usable_pages; i++) if (!mem_map[i]) {
        mem_map[i] = 1;
        used_pages++;
#ifdef RPIOS_TEST
        if (!++page_generation[i]) ++page_generation[i];
        page_owner[i] = owner_tag(current);
#endif
        unsigned long page = LOW_MEMORY + i * PAGE_SIZE;
        irq_restore(flags);
        memzero(page + VA_START, PAGE_SIZE);
        return page;
    }
    irq_restore(flags);
    return 0;
}
int memory_free_checked(unsigned long p, unsigned int generation) {
    if (p >= VA_START) p -= VA_START;
    unsigned long flags = irq_save();
    if (p < LOW_MEMORY || p >= LOW_MEMORY + usable_pages * PAGE_SIZE || (p & (PAGE_SIZE - 1))) {
        irq_restore(flags); return -1;
    }
    unsigned long i = (p - LOW_MEMORY) / PAGE_SIZE;
    if (!mem_map[i]) { irq_restore(flags); return -1; }
#ifdef RPIOS_TEST
    if (generation != page_generation[i]) { irq_restore(flags); return -1; }
    page_owner[i] = 0;
#else
    (void)generation;
#endif
    mem_map[i] = 0;
    used_pages--;
    irq_restore(flags);
    return 0;
}
void free_page(unsigned long p) {
    if (memory_free_checked(p, memory_page_generation(p))) panic("Invalid/double page free");
}

unsigned long allocate_kernel_page()
{
    unsigned long page = get_free_page();
    if (page == 0) {
        return 0;
    }
    return page + VA_START;
}


unsigned long allocate_user_page_flags(struct task_struct *task, unsigned long va, unsigned long permissions)
{
    unsigned long page = get_free_page();
    if (!page) return 0;
    if (map_page_flags(task, va, page, permissions) < 0) {
        free_page(page);
        return 0;
    }
    return page + VA_START;
}

unsigned long allocate_user_page(struct task_struct *task, unsigned long va) {
    return allocate_user_page_flags(task, va, USER_RW);
}
int map_page(struct task_struct *task, unsigned long va, unsigned long page) {
    return map_page_flags(task, va, page, USER_RW);
}
/* Caller owns page; on failure all newly created table pages are rolled back. */
int map_page_flags(struct task_struct *task, unsigned long va, unsigned long page, unsigned long permissions)
{
    struct mm_struct *mm = &task->mm;
    unsigned long *created_entries[3];
    int created = 0;
    int original_count = mm->kernel_pages_count;
    unsigned long original_pgd = mm->pgd;
    const unsigned long shifts[] = {PGD_SHIFT, PUD_SHIFT, PMD_SHIFT};
    unsigned long flags = irq_save();
    if ((permissions != USER_RX && permissions != USER_RO && permissions != USER_RW) || va >= (1UL << 48) || (va & (PAGE_SIZE - 1)) ||
        page < LOW_MEMORY || page >= LOW_MEMORY + usable_pages * PAGE_SIZE || (page & (PAGE_SIZE - 1)) ||
        mm->user_pages_count >= MAX_PROCESS_PAGES)
        goto fail;
    if (!mm->pgd) {
        if (mm->kernel_pages_count >= MAX_PROCESS_PAGES) goto fail;
        unsigned long pa = get_free_page();
        if (!pa) goto fail;
        mm->pgd = pa;
        memory_set_owner(pa, task);
        mm->kernel_generations[mm->kernel_pages_count] = memory_page_generation(pa);
        mm->kernel_pages[mm->kernel_pages_count++] = pa;
    }
    unsigned long table_pa = mm->pgd;
    for (int level = 0; level < 3; level++) {
        unsigned long *table = (unsigned long *)(table_pa + VA_START);
        unsigned long *entry = &table[(va >> shifts[level]) & (PTRS_PER_TABLE - 1)];
        if (!*entry) {
            if (mm->kernel_pages_count >= MAX_PROCESS_PAGES) goto fail;
            unsigned long pa = get_free_page();
            if (!pa) goto fail;
            memory_set_owner(pa, task);
            mm->kernel_generations[mm->kernel_pages_count] = memory_page_generation(pa);
            mm->kernel_pages[mm->kernel_pages_count++] = pa;
            *entry = pa | MM_TYPE_PAGE_TABLE;
            created_entries[created++] = entry;
        }
        table_pa = *entry & PAGE_MASK;
    }
    unsigned long *pte = (unsigned long *)(table_pa + VA_START);
    unsigned long idx = (va >> PAGE_SHIFT) & (PTRS_PER_TABLE - 1);
    if (pte[idx]) goto fail; /* no replacement or duplicate tracking */
    memory_set_owner(page, task);
    pte[idx] = page | MMU_PTE_FLAGS | permissions;
    mm->user_pages[mm->user_pages_count++] = (struct user_page){page, va, permissions, memory_page_generation(page)};
    memory_barrier();
    irq_restore(flags);
    return 0;
fail:
    /* Clear all parent descriptors before releasing any page. */
    while (created) *created_entries[--created] = 0;
    memory_barrier();
    if (task == current && original_pgd) set_pgd(original_pgd);
    while (mm->kernel_pages_count > original_count) {
        unsigned long pa = mm->kernel_pages[--mm->kernel_pages_count];
        mm->kernel_pages[mm->kernel_pages_count] = 0;
        if (memory_free_owned(pa, mm->kernel_generations[mm->kernel_pages_count], task)) panic("Stale table page");
        mm->kernel_generations[mm->kernel_pages_count] = 0;
    }
    mm->pgd = original_pgd;
    irq_restore(flags);
    return -1;
}

/* Only call when the address space is not installed in TTBR0_EL1. */
void destroy_address_space(struct task_struct *task)
{
    struct mm_struct *mm = &task->mm;
#ifndef HOST_TEST
    unsigned long active;
    __asm__ volatile("mrs %0, ttbr0_el1" : "=r"(active));
    if (mm->pgd && (active & PAGE_MASK) == mm->pgd) panic("Destroy active address space");
#endif
    for (int i = 0; i < mm->user_pages_count; i++)
        if (memory_free_owned(mm->user_pages[i].phys_addr, mm->user_pages[i].generation, task)) panic("Stale user page");
    for (int i = 0; i < mm->kernel_pages_count; i++)
        if (memory_free_owned(mm->kernel_pages[i], mm->kernel_generations[i], task)) panic("Stale table page");
    mm->pgd = 0;
    mm->user_pages_count = 0;
    mm->kernel_pages_count = 0;
    mm->stack_start = mm->stack_end = 0;
}

int do_mem_abort(unsigned long addr, unsigned long esr)
{
    unsigned long dfs = esr & 0x3f;
    /* Existing layout has only a one-page lazy stack, not a general heap. */
    if ((dfs & 0x3c) != 0x04 || addr < current->mm.stack_start ||
        addr >= current->mm.stack_end || addr >= (1UL << 48)) return -1;
    if (!allocate_user_page(current, addr & PAGE_MASK)) return -1;
    set_pgd(current->mm.pgd);
    return 0;
}

/* Resolve through tracked EL0 pages, never dereference raw user VAs in EL1. */
static unsigned char *user_byte_ptr(unsigned long va, int write)
{
    if (va >= (1UL << 48)) return 0;
    unsigned long base = va & PAGE_MASK;
    for (int i = 0; i < current->mm.user_pages_count; i++) {
        struct user_page *p = &current->mm.user_pages[i];
        if (p->virt_addr == base) {
            if (write && (p->permissions & MM_PTE_RO)) return 0;
            return (unsigned char *)(p->phys_addr + VA_START + (va - base));
        }
    }
    if (va >= current->mm.stack_start && va < current->mm.stack_end) {
        unsigned long kva = allocate_user_page(current, base);
        if (kva) {
            set_pgd(current->mm.pgd);
            return (unsigned char *)(kva + (va - base));
        }
    }
    return 0;
}

static int user_range_ok(unsigned long va, unsigned long n)
{
    return va < (1UL << 48) && n <= (1UL << 48) - va;
}

int copy_from_user(void *dst, const void *src, unsigned long n)
{
    unsigned long va = (unsigned long)src;
    if (!user_range_ok(va, n)) return -1;
    for (unsigned long i = 0; i < n; i++) {
        unsigned char *p = user_byte_ptr(va + i, 0);
        if (!p) return -1;
        ((unsigned char *)dst)[i] = *p;
    }
    return 0;
}

int copy_to_user(void *dst, const void *src, unsigned long n)
{
    unsigned long va = (unsigned long)dst;
    if (!user_range_ok(va, n)) return -1;
    /* Validate entire range first to avoid partial copy on invalid pointers. */
    for (unsigned long i = 0; i < n; i++)
        if (!user_byte_ptr(va + i, 1)) return -1;
    for (unsigned long i = 0; i < n; i++)
        *user_byte_ptr(va + i, 1) = ((const unsigned char *)src)[i];
    return 0;
}

int copy_string_from_user(char *dst, const char *src, unsigned long cap)
{
    unsigned long va = (unsigned long)src;
    if (!cap || va >= (1UL << 48)) return -1;
    for (unsigned long i = 0; i < cap; i++) {
        if (i >= (1UL << 48) - va) return -1;
        unsigned char *p = user_byte_ptr(va + i, 0);
        if (!p) return -1;
        dst[i] = *p;
        if (!dst[i]) return 0;
    }
    return -1;
}

int copy_virt_memory(struct task_struct *dst)
{
    struct task_struct *src = current;
    dst->mm.stack_start = src->mm.stack_start;
    dst->mm.stack_end = src->mm.stack_end;
    for (int i = 0; i < src->mm.user_pages_count; i++) {
        unsigned long kernel_va = allocate_user_page_flags(dst, src->mm.user_pages[i].virt_addr, src->mm.user_pages[i].permissions);
        if (kernel_va == 0) {
            return -1;
        }
        memcpy((void *)kernel_va, (void *)(src->mm.user_pages[i].phys_addr + VA_START), PAGE_SIZE);
    }
    return 0;
}


void print_mem_info(void) {
    unsigned long flags = irq_save();
    unsigned long used = used_pages, total = usable_pages;
    irq_restore(flags);
    printf("Memory: total=%lu used=%lu free=%lu pages (4 KiB/page)\n", total, used, total-used);
}

void *memcpy(void *dst, const void *src, unsigned long n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

void *memset(void *dst, int c, unsigned long n) {
    unsigned char *d = (unsigned char *)dst;
    while (n--) {
        *d++ = (unsigned char)c;
    }
    return dst;
}
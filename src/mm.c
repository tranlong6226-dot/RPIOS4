#include "mm.h"
#include "mmu.h"
#include "sche.h"
#include "printf.h"


static unsigned short mem_map[PAGING_PAGES] = {0,};

unsigned long get_free_page()
{
    for (int i = 0; i < PAGING_PAGES; i++) {
        if (mem_map[i] == 0) {
            mem_map[i] = 1;
            unsigned long page = LOW_MEMORY + i * PAGE_SIZE;
            memzero(page + VA_START, PAGE_SIZE);
            return page;
        }
    }
    return 0;
}

// void free_page(unsigned long p) {
//     mem_map[(p - LOW_MEMORY) / PAGE_SIZE] = 0;
// }

void free_page(unsigned long p)
{
    if (p >= VA_START) {
        p -= VA_START;
    }
    if (p < LOW_MEMORY || p >= HIGH_MEMORY) {
        return;
    }
    mem_map[(p - LOW_MEMORY) / PAGE_SIZE] = 0;
}

unsigned long allocate_kernel_page()
{
    unsigned long page = get_free_page();
    if (page == 0) {
        return 0;
    }
    return page + VA_START;
}


unsigned long allocate_user_page(struct task_struct *task, unsigned long va)
{
    unsigned long page = get_free_page();
    if (page == 0) {
        return 0;
    }
    map_page(task, va, page);
    return page + VA_START;
}

void map_table_entry(unsigned long *pte, unsigned long va, unsigned long pa)
{
    unsigned long index = va >> PAGE_SHIFT;
    index = index & (PTRS_PER_TABLE - 1);
    unsigned long entry = pa | MMU_PTE_FLAGS;
    pte[index] = entry;
}

unsigned long map_table(unsigned long *table, unsigned long shift, unsigned long va, int *new_table)
{
    unsigned long index = va >> shift;
    index = index & (PTRS_PER_TABLE - 1);
    if (!table[index]) {
        *new_table = 1;
        unsigned long next_level_table = get_free_page();
        unsigned long entry = next_level_table | MM_TYPE_PAGE_TABLE;
        table[index] = entry;
        return next_level_table;
    } else {
        *new_table = 0;
    }
    return table[index] & PAGE_MASK;
}


void map_page(struct task_struct *task, unsigned long va, unsigned long page)
{
    unsigned long pgd;
    if (!task->mm.pgd) {
        task->mm.pgd = get_free_page();
        task->mm.kernel_pages[++task->mm.kernel_pages_count] = task->mm.pgd;
    }
    pgd = task->mm.pgd;
    int new_table;
    unsigned long pud = map_table((unsigned long *)(pgd + VA_START), PGD_SHIFT, va, &new_table);
    if (new_table) {
        task->mm.kernel_pages[++task->mm.kernel_pages_count] = pud;
    }
    unsigned long pmd = map_table((unsigned long *)(pud + VA_START), PUD_SHIFT, va, &new_table);
    if (new_table) {
        task->mm.kernel_pages[++task->mm.kernel_pages_count] = pmd;
    }
    unsigned long pte = map_table((unsigned long *)(pmd + VA_START), PMD_SHIFT, va, &new_table);
    if (new_table) {
        task->mm.kernel_pages[++task->mm.kernel_pages_count] = pte;
    }
    map_table_entry((unsigned long *)(pte + VA_START), va, page);
    struct user_page p = {page, va};
    task->mm.user_pages[task->mm.user_pages_count++] = p;
}

// int do_mem_abort(unsigned long addr, unsigned long esr)
// {
//     unsigned long dfs = (esr & 0b111111);
//     if ((dfs & 0b111100) == 0b100) {
//         unsigned long page = get_free_page();
//         if (page == 0) {
//             return -1;
//         }
//         map_page(current, addr & PAGE_MASK, page);
//         return 0;
//     }
//     return -1;
// }

int do_mem_abort(unsigned long addr, unsigned long esr)
{
    // Chan tuyet doi EL0 truy cap vung dia chi cao cua Kernel
    if (addr >= VA_START) {
        printf("[SECURITY] EL0 tried to access Kernel VA: 0x%lx!\n", addr);
        return -1;
    }

    unsigned long dfs = (esr & 0b111111);
    if ((dfs & 0b111100) == 0b000100) {
        unsigned long page = get_free_page();
        if (page == 0) {
            return -1;
        }
        unsigned long aligned_va = addr & PAGE_MASK;
        map_page(current, aligned_va, page);
        return 0;
    }
    return -1;
}


int copy_virt_memory(struct task_struct *dst)
{
    struct task_struct *src = current;
    for (int i = 0; i < src->mm.user_pages_count; i++) {
        unsigned long kernel_va = allocate_user_page(dst, src->mm.user_pages[i].virt_addr);
        if (kernel_va == 0) {
            return -1;
        }
        memcpy((void *)kernel_va, (void *)(src->mm.user_pages[i].phys_addr + VA_START), PAGE_SIZE);
    }
    return 0;
}


void print_mem_info(void) {
    int used = 0;
    for (int i = 0; i < PAGING_PAGES; i++) {
        if (mem_map[i]) {
            used++;
        }
    }
    int free_pages = PAGING_PAGES - used;
    printf("Memory Usage:\n");
    printf("  Total pages : %d (%d KB)\n", PAGING_PAGES, (PAGING_PAGES * PAGE_SIZE) / 1024);
    printf("  Used pages  : %d (%d KB)\n", used, (used * PAGE_SIZE) / 1024);
    printf("  Free pages  : %d (%d KB)\n", free_pages, (free_pages * PAGE_SIZE) / 1024);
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
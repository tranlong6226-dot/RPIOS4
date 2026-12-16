#ifdef RPIOS_TEST
#include "mm.h"
#include "mmu.h"
#include "sche.h"
#include "irq.h"
#include "printf.h"
#include "panic.h"
#include "fork.h"

static struct task_struct probe;
#define CHECK(condition) do { if (!(condition)) panic("kernel selftest: " #condition); } while (0)

void kernel_run_tests(void)
{
    unsigned long before = memory_used_pages();
    unsigned long flags = irq_save(), inner = irq_save();
    irq_restore(inner);
    unsigned long observed = irq_save();
    CHECK(observed & (1UL << 7));
    irq_restore(observed);
    irq_restore(flags);
    for (long n = 0; n <= 5; n++) {
        memset(&probe, 0, sizeof(probe));
        memory_fail_after(n);
        unsigned long page = allocate_user_page(&probe, 0);
        memory_fail_after(-1);
        CHECK((n == 5) == (page != 0));
        if (page) destroy_address_space(&probe);
        CHECK(memory_used_pages() == before);
        CHECK(!probe.mm.pgd && !probe.mm.kernel_pages_count && !probe.mm.user_pages_count);
    }
    unsigned long page = get_free_page();
    unsigned int generation = memory_page_generation(page);
    CHECK(page && !(page & (PAGE_SIZE - 1)));
    CHECK(memory_free_checked(page + 1, generation) < 0);
    CHECK(memory_free_checked(page, generation) == 0);
    CHECK(memory_free_checked(page, generation) < 0);
    unsigned long reused = get_free_page();
    CHECK(reused == page);
    CHECK(memory_free_checked(reused, generation) < 0);
    memory_set_owner(reused, &probe);
    CHECK(memory_free_owned(reused, memory_page_generation(reused), current) < 0);
    CHECK(memory_free_owned(reused, memory_page_generation(reused), &probe) == 0);

    CHECK(allocate_user_page_flags(&probe, 0, USER_RO));
    CHECK(!allocate_user_page(&probe, 0));
    CHECK(probe.mm.user_pages_count == 1);
    CHECK(allocate_user_page(&probe, PAGE_SIZE));
    unsigned long table = probe.mm.pgd;
    for (int level = 0; level < 3; level++) table = *(unsigned long *)(table + VA_START) & PAGE_MASK;
    unsigned long *leaf = (unsigned long *)(table + VA_START);
    CHECK((leaf[0] & (MM_PTE_RO | MM_PTE_PXN | MM_PTE_UXN)) == USER_RO);
    CHECK((leaf[1] & (MM_PTE_RO | MM_PTE_PXN | MM_PTE_UXN)) == USER_RW);
    struct task_struct *saved = current;
    current = &probe; /* IRQ still masked at boot; no address space is installed. */
    char byte = 'K', result = 0;
    CHECK(copy_to_user((void *)0, &byte, 1) < 0);
    CHECK(copy_to_user((void *)PAGE_SIZE, &byte, 1) == 0);
    CHECK(copy_from_user(&result, (void *)PAGE_SIZE, 1) == 0 && result == 'K');
    CHECK(copy_to_user((void *)(2 * PAGE_SIZE - 1), &byte, 2) < 0);
    CHECK(copy_from_user(&result, (void *)VA_START, 1) < 0);
    current = saved;
    destroy_address_space(&probe);
    CHECK(memory_used_pages() == before);

    for (int i = 0; i < MAX_PROCESS_PAGES; i++) CHECK(allocate_user_page(&probe, (unsigned long)i * PAGE_SIZE));
    CHECK(!allocate_user_page(&probe, MAX_PROCESS_PAGES * PAGE_SIZE));
    destroy_address_space(&probe);
    /* Dispersed PGD slots exhaust table metadata before data metadata. */
    for (int i = 0; i < 5; i++) CHECK(allocate_user_page(&probe, (unsigned long)i << PGD_SHIFT));
    unsigned long used = memory_used_pages();
    CHECK(!allocate_user_page(&probe, 5UL << PGD_SHIFT));
    CHECK(memory_used_pages() == used && probe.mm.user_pages_count == 5);
    destroy_address_space(&probe);
    CHECK(memory_used_pages() == before);
    /* Exercise the real fork cleanup at PCB, data and every table allocation.
     * The synthetic parent/children are never installed in TTBR0 or run. */
    struct task_struct *parent = (struct task_struct *)allocate_kernel_page();
    CHECK(parent != 0);
    parent->priority = 1;
    CHECK(allocate_user_page(parent, 0));
    saved = current;
    current = parent;
    unsigned long parent_pages = memory_used_pages();
    for (long n = 0; n <= 6; n++) {
        memory_fail_after(n);
        int pid = copy_process(0, 0, 0, 0);
        memory_fail_after(-1);
        CHECK((n == 6) == (pid > 0));
        CHECK(parent->preempt_count == 0);
        if (pid > 0) {
            struct task_struct *child = task[pid];
            CHECK(child->mm.user_pages_count == 1);
            task[pid] = 0;
            destroy_address_space(child);
            CHECK(memory_free_owned((unsigned long)child, child->page_generation, child) == 0);
        }
        CHECK(memory_used_pages() == parent_pages && task[1] == 0);
    }
    current = saved;
    destroy_address_space(parent);
    free_page((unsigned long)parent);
    CHECK(memory_used_pages() == before);
    printf("[SELFTEST] kernel allocator/mapping/usercopy/IRQ: PASS\n");
}
#endif

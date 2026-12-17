#include "ramfs.h"
#include "mm.h"
#include "sche.h"
#include "printf.h"
#include "panic.h"

static struct ramfs_file files[RAMFS_MAX_FILES];

static int same_name(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static int valid_name(const char *name) {
    if (!name || !name[0]) return 0;
    for (int i = 1; i < RAMFS_MAX_NAME; i++) if (!name[i]) return 1;
    return 0;
}
static int find_file(const char *name) {
    for (int i = 0; i < RAMFS_MAX_FILES; i++)
        if (files[i].used && same_name(files[i].name, name)) return i;
    return -1;
}
/* All *_locked helpers require preemption disabled; no helper sleeps. */
static int create_locked(const char *name) {
    if (find_file(name) >= 0) return -2;
    int slot = -1;
    for (int i = 0; i < RAMFS_MAX_FILES; i++)
        if (!files[i].used) { slot = i; break; }
    if (slot < 0) return -3;
    unsigned long page = get_free_page();
    if (!page) return -4;
    struct ramfs_file *f = &files[slot];
    f->data = (char *)(page + VA_START);
    memory_set_owner(page, 0);
    f->generation = memory_page_generation(page);
    f->size = 0;
    int i;
    for (i = 0; name[i]; i++) f->name[i] = name[i];
    f->name[i] = 0;
    f->used = 1;
    return slot;
}
void ramfs_init(void) {
    preempt_disable();
    memset(files, 0, sizeof(files));
    preempt_enable();
    const char *msg = "Welcome to RPi4 Bare-Metal OS RamFS!\n";
    int n = 0;
    while (msg[n]) n++;
    ramfs_write("readme.txt", msg, n);
}
int ramfs_create(const char *name) {
    if (!valid_name(name)) return -1;
    preempt_disable();
    int ret = create_locked(name);
    preempt_enable();
    return ret < 0 ? ret : 0;
}
int ramfs_write(const char *name, const char *buf, int len) {
    if (!valid_name(name) || !buf || len < 0 || len >= RAMFS_MAX_SIZE) return -1;
    preempt_disable();
    int idx = find_file(name);
    if (idx < 0) idx = create_locked(name);
    if (idx < 0 || idx >= RAMFS_MAX_FILES) {
        preempt_enable();
        return idx < 0 ? idx : -1;
    }
    memcpy(files[idx].data, buf, (unsigned long)len);
    files[idx].data[len] = 0;
    files[idx].size = len;
    preempt_enable();
    return len;
}
int ramfs_read_at(const char *name, char *buf, int capacity, unsigned long offset) {
    if (!valid_name(name) || !buf || capacity < 2 || capacity > RAMFS_MAX_SIZE) return -1;
    preempt_disable();
    int idx = find_file(name);
    if (idx < 0) { preempt_enable(); return -1; }
    int n = 0;
    if (offset < (unsigned long)files[idx].size) {
        n = files[idx].size - (int)offset;
        if (n > capacity - 1) n = capacity - 1;
        memcpy(buf, files[idx].data + offset, (unsigned long)n);
    }
    buf[n] = 0;
    preempt_enable();
    return n;
}
int ramfs_read(const char *name, char *buf, int capacity) {
    if (capacity == 1) {
        if (!valid_name(name) || !buf) return -1;
        preempt_disable();
        int idx = find_file(name);
        if (idx >= 0) buf[0] = 0;
        preempt_enable();
        return idx < 0 ? -1 : 0;
    }
    return ramfs_read_at(name, buf, capacity, 0);
}
int ramfs_delete(const char *name) {
    if (!valid_name(name)) return -1;
    preempt_disable();
    int idx = find_file(name);
    if (idx < 0) { preempt_enable(); return -1; }
    unsigned long page = (unsigned long)files[idx].data;
    unsigned int generation = files[idx].generation;
    memset(&files[idx], 0, sizeof(files[idx]));
    if (memory_free_owned(page, generation, 0)) panic("Stale RamFS page");
    preempt_enable();
    return 0;
}
void ramfs_ls(void) {
    int count = 0;
    printf("\033[1mNAME                            | SIZE (bytes)\033[0m\n");
    printf("--------------------------------+-------------\n");
    for (int i = 0; i < RAMFS_MAX_FILES; i++) {
        if (files[i].used) {
            int len = 0;
            while (files[i].name[len]) len++;
            printf("\033[1;36m%s\033[0m", files[i].name);
            for (int j = len; j < 31; j++) {
                printf(" ");
            }
            printf(" | %12u\n", (unsigned int)files[i].size);
            count++;
        }
    }
    if (count == 0) {
        printf("(empty)\n");
    }
}

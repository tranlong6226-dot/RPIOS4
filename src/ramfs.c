#include "ramfs.h"
#include "mm.h"
#include "printf.h"

static struct ramfs_file files[RAMFS_MAX_FILES];

static int k_strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static void k_strncpy(char *dst, const char *src, int max_len) {
    int i = 0;
    while (i < max_len - 1 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int find_file(const char *name) {
    for (int i = 0; i < RAMFS_MAX_FILES; i++) {
        if (files[i].used && k_strcmp(files[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

void ramfs_init(void) {
    for (int i = 0; i < RAMFS_MAX_FILES; i++) {
        files[i].used = 0;
        files[i].data = 0;
        files[i].size = 0;
        files[i].name[0] = '\0';
    }

    // Tạo sẵn 1 file mẫu để test ngay khi boot
    const char *msg = "Welcome to RPi4 Bare-Metal OS RamFS!\n";
    int len = 0;
    while (msg[len]) len++;
    ramfs_write("readme.txt", msg, len);
}

int ramfs_create(const char *name) {
    if (!name || name[0] == '\0') return -1;
    if (find_file(name) >= 0) return -2; // File đã tồn tại

    int slot = -1;
    for (int i = 0; i < RAMFS_MAX_FILES; i++) {
        if (!files[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return -3; // Hết slot

    unsigned long phys_page = get_free_page();
    if (phys_page == 0) return -4; // Hết RAM

    files[slot].used = 1;
    files[slot].data = (char *)(phys_page + VA_START);
    files[slot].size = 0;
    k_strncpy(files[slot].name, name, RAMFS_MAX_NAME);
    return 0;
}

int ramfs_write(const char *name, const char *buf, int len) {
    if (!name || name[0] == '\0' || !buf || len < 0) return -1;

    int idx = find_file(name);
    if (idx < 0) {
        int err = ramfs_create(name);
        if (err < 0) return err;
        idx = find_file(name);
    }

    if (len > RAMFS_MAX_SIZE - 1) {
        len = RAMFS_MAX_SIZE - 1;
    }

    for (int i = 0; i < len; i++) {
        files[idx].data[i] = buf[i];
    }
    files[idx].data[len] = '\0';
    files[idx].size = len;
    return len;
}

int ramfs_read(const char *name, char *buf, int max_len) {
    if (!name || !buf || max_len <= 0) return -1;

    int idx = find_file(name);
    if (idx < 0) return -1;

    int n = files[idx].size;
    if (n > max_len - 1) {
        n = max_len - 1;
    }

    for (int i = 0; i < n; i++) {
        buf[i] = files[idx].data[i];
    }
    buf[n] = '\0';
    return n;
}

int ramfs_delete(const char *name) {
    int idx = find_file(name);
    if (idx < 0) return -1;

    if (files[idx].data) {
        free_page((unsigned long)files[idx].data);
    }
    files[idx].data = 0;
    files[idx].size = 0;
    files[idx].used = 0;
    files[idx].name[0] = '\0';
    return 0;
}

void ramfs_ls(void) {
    int count = 0;
    printf("NAME                 | SIZE (bytes)\n");
    printf("---------------------+-------------\n");
    for (int i = 0; i < RAMFS_MAX_FILES; i++) {
        if (files[i].used) {
            printf("%s", files[i].name);
            int len = 0;
            while (files[i].name[len]) len++;
            for (int j = len; j < 20; j++) {
                printf(" ");
            }
            printf(" | %d\n", files[i].size);
            count++;
        }
    }
    if (count == 0) {
        printf("(empty)\n");
    }
}
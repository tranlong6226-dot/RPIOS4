#pragma once

#define RAMFS_MAX_FILES 32
#define RAMFS_MAX_NAME  32
#define RAMFS_MAX_SIZE  4096

struct ramfs_file {
    unsigned int generation;
    char name[RAMFS_MAX_NAME];
    char *data;     // Địa chỉ ảo Kernel (VA_START + physical_page)
    int size;       // Số byte dữ liệu hiện có
    int used;       // 1 = đang sử dụng, 0 = trống
};

void ramfs_init(void);
int ramfs_create(const char *name);
int ramfs_write(const char *name, const char *buf, int len);
int ramfs_read(const char *name, char *buf, int max_len);
int ramfs_read_at(const char *name, char *buf, int capacity, unsigned long offset);
int ramfs_delete(const char *name);
void ramfs_ls(void);

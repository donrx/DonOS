#pragma once
#include <stdint.h>
#include "result.h"

typedef struct {
    uint8_t name[8];
    uint8_t ext[3];
    uint8_t attr;
    uint8_t _reversed[10];
    uint16_t time;
    uint16_t date;
    uint16_t start_cluster;
    uint32_t size;
} __attribute__((packed)) FAT12_DirEntry;

void fat12_make83(const char* input, char out[11]);
DonResult fat12_init(void);
void fat12_list_root(void(*cb)(FAT12_DirEntry*));
void fat12_list_dir(uint16_t start_cluster, void(*cb)(FAT12_DirEntry*));
DonResult fat12_find(const char* name83, FAT12_DirEntry* out); // now takes a path, not name83
DonResult fat12_open (const char* path);
DonResult fat12_read (int fd, uint8_t* buf, uint32_t count);
DonResult fat12_close(int fd);
uint32_t fat12_get_size(int fd);
DonResult fat12_create_file(const char* path);
DonResult fat12_mkdir(const char* path);
DonResult fat12_flush(void);
DonResult fat12_write(int fd, const uint8_t* buf, uint32_t count);
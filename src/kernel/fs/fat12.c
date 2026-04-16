#include "fat12.h"
#include "drivers/floppy.h"
#include "lib/string.h"
#include "lib/kmalloc.h"
#include "video/vga.h"

#define MAX_OPEN_FILES 16
#define FLOPPY_SECTORS 2880
static uint8_t* floppy_cache = 0;
static uint8_t dirty[FLOPPY_SECTORS];

typedef struct {
    uint8_t in_use;
    uint8_t* data;
    uint32_t file_size;
    uint32_t offset;
} FAT12_FD;

static FAT12_FD fd_table[MAX_OPEN_FILES];

// BPB fields (we read it at boot.asm)
static uint16_t bytes_per_sector;
static uint8_t sectors_per_cluster;
static uint16_t reserved_sectors;
static uint8_t num_fats;
static uint16_t root_entry_count;
static uint16_t sectors_per_fat;

// computed layout
static uint32_t fat_lba; // first sector of FAT
static uint32_t root_lba; // first sector of root directory
static uint32_t root_sectors; // size of root (in sector)
static uint32_t data_lba; // first sector of cluster 2 (data)

// Buffers
#define FAT_BUF_SECTORS 9
static uint8_t fat_cache[FAT_BUF_SECTORS * 512]; // entire FAT1 cahced in RAM
static uint8_t sector_buf[512]; // scratch buffer for one sector

// Helpers

static DonResult cache_read(uint32_t lba, uint8_t* buf){
    if(!floppy_cache) return DON_FAT_IO_ERROR;
    memcpy(buf, floppy_cache + lba * 512, 512);
    return 0;
}

static DonResult cache_write(uint32_t lba, uint8_t* buf){
    if(!floppy_cache) return DON_FAT_IO_ERROR;
    memcpy(floppy_cache + lba * 512, buf, 512);
    dirty[lba] = 1;
    return 0;
}

// next cluster
static uint16_t fat12_next_cluster(uint16_t cluster){
    uint16_t offset = cluster + (cluster / 2); // 1.5 bytes per entry
    uint16_t entry = *(uint16_t*)&fat_cache[offset];
    return (cluster & 1) ? (entry >> 4) : (entry & 0x0FFF);
}

// cluster 2 is the first data cluster
static uint32_t cluster_to_lba(uint16_t cluster){
    return data_lba + (uint32_t)(cluster - 2) * sectors_per_cluster;
}

static int scan_sector(void (*cb)(FAT12_DirEntry*)){
    FAT12_DirEntry* entries = (FAT12_DirEntry*) sector_buf;
    int per_sector = 512 / sizeof(FAT12_DirEntry);
    for (int i = 0; i < per_sector; i++){
        FAT12_DirEntry* e = &entries[i];
        if(e->name[0] == 0x00) return -1; // end of dir
        if(e->name[0] == 0xE5) continue; // deleted
        if(e->name[0] == '.') continue; // not need to show to the user
        if(e->attr & 0x08) continue; // skip disk label
        if((e->attr & 0x0F) == 0x0F) continue; // the disk name
        cb(e); // callback 
    }
    return 0;
}

void fat12_make83(const char* input, char out[11]){
    memset(out, ' ', 11); // clear to empty string
    int i = 0, o = 0;

    // copy up to 8 chars of name (stop at '.' or end)
    while(input[i] && input[i] != '.' && o < 8){
        char c = input[i++];
        out[o++] = (c >= 'a' && c <= 'z') ? c - 32 : c; // to uppercase
    }

    // skip the dot
    while(input[i] && input[i] != '.'){
        i++;
    }

    if (input[i] == '.') i++;

    // copy up to 3 chars of extension
    o = 8;
    while(input[i] && o < 11){
        char c = input[i++];
        out[o++] = (c >= 'a' && c <= 'z') ? c - 32 : c;
    }
}

DonResult fat12_init(void){
    DonResult err;
    // cache the disk
    uint32_t cache_size = FLOPPY_SECTORS * 512;
    floppy_cache = (uint8_t*)kmalloc(cache_size);

    if(!floppy_cache){
        return DON_OOM;
    }

    if((err = floppy_cache_disk(floppy_cache)) != 0){
        return err;
    }

    if (cache_read(0, sector_buf) != 0) return DON_FAT_IO_ERROR;

    // BPB offsets are defined by the FAT spec;
    bytes_per_sector = *(uint16_t*)(sector_buf + 0x0B);
    sectors_per_cluster = sector_buf[0x0D];
    reserved_sectors = *(uint16_t*)(sector_buf + 0x0E);
    num_fats = sector_buf[0x10];
    root_entry_count = *(uint16_t*)(sector_buf + 0x11);
    sectors_per_fat = *(uint16_t*)(sector_buf + 0x16);

    if (bytes_per_sector == 0) return DON_FAT_CORRUPT;

    fat_lba = reserved_sectors;
    root_lba = fat_lba + (uint32_t)num_fats * sectors_per_fat;
    root_sectors = (root_entry_count * 32 + bytes_per_sector - 1) / bytes_per_sector;
    data_lba = root_lba + root_sectors;

    // cache the entire FAT1
    for (uint32_t i = 0; i < sectors_per_fat; i++){
        if (cache_read(fat_lba + i, fat_cache + i * 512) != 0) return DON_FAT_IO_ERROR;
    }

    return 0;
}

void fat12_list_root(void (*cb)(FAT12_DirEntry*)){
    for(uint32_t s = 0; s < root_sectors; s++){
        if (cache_read(root_lba + s, sector_buf) != 0) return;
        if (scan_sector(cb) == -1) return;
    }
}

void fat12_list_dir(uint16_t start_cluster, void (*cb)(FAT12_DirEntry*)){
    uint16_t cluster = start_cluster;
    while (cluster >= 0x002 && cluster < 0xFF8){
        uint32_t lba = cluster_to_lba(cluster);
        for (uint8_t s = 0; s < sectors_per_cluster; s++){
            if (cache_read(lba + s, sector_buf) != 0) return;
            if (scan_sector(cb) == -1) return;
        }
        cluster = fat12_next_cluster(cluster);
    }
}

// Finding files / directories

static int scan_sector_find(const char* name83, FAT12_DirEntry* out){
    FAT12_DirEntry* entries = (FAT12_DirEntry*) sector_buf;
    int per_sector = 512 / sizeof(FAT12_DirEntry);
    for (int i = 0; i < per_sector; i++){
        FAT12_DirEntry* e = &entries[i];
        if(e->name[0] == 0x00) return -1; // end of dir
        if(e->name[0] == 0xE5) continue; // deleted
        if(e->attr & 0x08) continue;
        if((e->attr & 0x0F) == 0x0F) continue;; // the disk name
        if (memcmp(e->name, name83, 11) == 0){
            *out = *e;
            
            return 0;
        }
    }
    return 1;
}

static DonResult find_in_root(const char* name83, FAT12_DirEntry* out){
    for(uint32_t s = 0; s < root_sectors; s++){
        if(cache_read(root_lba + s, sector_buf) != 0) return DON_FAT_IO_ERROR;
        int ret = scan_sector_find(name83, out);
        if (ret == 0) return DON_OK;
        if (ret == -1) break;
    }
    return DON_FAT_NOT_FOUND;
}

static DonResult find_in_dir(uint16_t start_cluster, const char* name83, FAT12_DirEntry* out){
    uint16_t cluster = start_cluster;
    while (cluster >= 0x002 && cluster < 0xFF8){
        uint32_t lba = cluster_to_lba(cluster);
        for (uint8_t s = 0; s < sectors_per_cluster; s++){
            if(cache_read(lba + s, sector_buf) != 0) return DON_FAT_IO_ERROR;
            int ret = scan_sector_find(name83, out);
            if (ret == 0) return DON_OK;
            if (ret == -1) break;
        }
        cluster = fat12_next_cluster(cluster);
    }
    return DON_FAT_NOT_FOUND;
}

DonResult fat12_find(const char* path, FAT12_DirEntry* out){
    if (*path == '/') path++;

    char name83[11];
    char component[13];
    const char* p = path;
    FAT12_DirEntry cur;
    memset(&cur, 0, sizeof(cur));
    int in_root = 1;
    uint16_t cur_cluster = 0;
    if(*p == '\0') return DON_FAT_BAD_PATH;

    while(*p){
        // extract up to '/' or the end
        int len = 0;
        while (p[len] && p[len] != '/') len++;

        if (len == 0) break;
        if (len > 12) return DON_FAT_BAD_PATH;

        memcpy(component, p, len);
        component[len] = '\0';
        p += len;
        if (*p == '/') p++; // skip '/'

        fat12_make83(component, name83);

        if(in_root){
            DonResult r = find_in_root(name83, &cur);
            if(r != DON_OK) return r;
            in_root = 0;
        } else{
            DonResult r = find_in_root(name83, &cur);
            if(r != DON_OK) return r;
        }

        cur_cluster = cur.start_cluster;
    }

    *out = cur;
    return 0;
}

static int fat12_read_file(FAT12_DirEntry* entry, uint8_t* buf, uint32_t max){
    uint32_t remaining = entry->size;
    uint32_t written = 0;
    uint16_t cluster = entry->start_cluster;

    while(cluster >= 0x002 && cluster < 0xFF8 && written < max && remaining > 0){
        uint32_t lba = cluster_to_lba(cluster);
        for (uint8_t s = 0; s < sectors_per_cluster; s++){
            if(cache_read(lba + s, sector_buf) != 0) return DON_FAT_IO_ERROR;
            uint32_t to_copy = 512;
            if (to_copy > remaining) to_copy = remaining;
            if (written + to_copy > max) to_copy = max - written;
            memcpy(buf + written, sector_buf, to_copy);
            written += to_copy;
            remaining -= to_copy;
            if (written >= max || remaining == 0) goto done;
        }
        cluster = fat12_next_cluster(cluster);
    }
    done:
        return (int)written;
}

DonResult fat12_open(const char* path){
    FAT12_DirEntry entry;

    DonResult r;
    if ((r = fat12_find(path, &entry)) != 0) return r;
    if (entry.attr & 0x10) return DON_FAT_IS_DIR; // is a directory

    int fd = -1;
    for (int i = 0; i < MAX_OPEN_FILES; i++){
        if (!fd_table[i].in_use){
            fd = i;
            break;
        }
    }
    if (fd == -1) return DON_FAT_TOO_MANY_OPEN; // table full

    fd_table[fd].data = kmalloc(entry.size);
    if (!fd_table[fd].data) return DON_OOM;

    int bytes = fat12_read_file(&entry, fd_table[fd].data, entry.size);
    if (bytes <= 0) { // empty
        kfree(fd_table[fd].data);
        return DON_FAT_IO_ERROR;
    }

    fd_table[fd].in_use = 1;
    fd_table[fd].file_size = (uint32_t) bytes;
    fd_table[fd].offset = 0;
    return fd;
}

DonResult fat12_read(int fd, uint8_t* buf, uint32_t count){
    if (fd < 0 || fd >= MAX_OPEN_FILES || !fd_table[fd].in_use) return DON_FAT_BAD_PATH;
    FAT12_FD* f = &fd_table[fd];
    uint32_t remaining = f->file_size - f->offset;
    if (count > remaining) count = remaining;
    if (count == 0) return 0;
    memcpy(buf, f->data + f->offset, count);
    f->offset += count;
    return (int)count;
}

DonResult fat12_write(int fd, const uint8_t* buf, uint32_t count){
    
}

DonResult fat12_close(int fd){
    if (fd < 0 || fd >= MAX_OPEN_FILES || !fd_table[fd].in_use) return DON_BAD_ARG;
    kfree(fd_table[fd].data);
    fd_table[fd].in_use = 0;
    return DON_OK;
}

uint32_t fat12_get_size(int fd){
    if (fd < 0 || fd >= MAX_OPEN_FILES || !fd_table[fd].in_use) return 0;
    return fd_table[fd].file_size;
}

static DonResult fat12_flush_fat(void){
    for (uint32_t i = 0; i < sectors_per_fat; i++){
        if(cache_write(fat_lba + i, fat_cache + i * 512) != 0) return DON_FAT_IO_ERROR;

        // also write FAT2
        if(cache_write(fat_lba + sectors_per_fat + i, fat_cache + i * 512) != 0) return DON_FAT_IO_ERROR;
    }
    return 0;
}

static uint16_t fat12_alloc_cluster(void){
    for(uint16_t c = 2; c < 2848; c++){ // 2848 = max clusters on 1.44MB
        if (fat12_next_cluster(c) == 0x000){ // free entry
            // mark as EOF
            uint16_t offset = c + (c / 2);
            if (c & 1){
                fat_cache[offset] = (fat_cache[offset] & 0x0F) | 0xF0;
                fat_cache[offset + 1] = 0xFF;
            } else {
                fat_cache[offset] = 0xFF;
                fat_cache[offset + 1] = (fat_cache[offset + 1] & 0xF0) | 0x0F;
            }
            return c;
        }
    }
    return 0; // disk full
}

static DonResult fat12_write_cluster(uint16_t cluster, uint8_t* buf){
    uint32_t lba = cluster_to_lba(cluster);
    for (uint8_t s = 0; s < sectors_per_cluster; s++){
        if(cache_write(lba + s, buf + s * 512) != 0) return DON_FAT_IO_ERROR;
    }
    return 0;
}

static void fat12_chain(uint16_t from, uint16_t to){
    uint16_t offset = from + (from / 2);
    if (from & 1){
        fat_cache[offset] = (fat_cache[offset] & 0x0F) | ((to << 4) & 0xF0);
        fat_cache[offset + 1] = (to >> 4) & 0xFF;
    } else {
        fat_cache[offset] = to & 0xFF;
        fat_cache[offset + 1] = (fat_cache[offset + 1] & 0xF0) | ((to >> 8) & 0x0F);
    }
}

static DonResult write_entry_root(FAT12_DirEntry* e){
    for (uint32_t s = 0; s < root_sectors; s++){
        if(cache_read(root_lba + s, sector_buf) != 0) return DON_FAT_IO_ERROR;
        FAT12_DirEntry* entries = (FAT12_DirEntry*)sector_buf;
        int per = 512 / sizeof(FAT12_DirEntry);
        for (int i = 0; i < per; i++){
            if (entries[i].name[0] != 0x00 && entries[i].name[0] != 0xE5) continue;
            entries[i] = *e;
            return cache_write(root_lba + s, sector_buf);
        }
    }
    return DON_FAT_DISK_FULL;
}

static DonResult write_entry_dir(uint16_t dir_cluster, FAT12_DirEntry* e){
    uint16_t cluster = dir_cluster;
    while (cluster >= 0x002 && cluster < 0xFF8){
        uint32_t lba = cluster_to_lba(cluster);
        for (uint8_t s = 0; s < sectors_per_cluster; s++){
            if (cache_read(lba + s, sector_buf) != 0) return DON_FAT_IO_ERROR;
            FAT12_DirEntry* entries = (FAT12_DirEntry*)sector_buf;
            int per = 512 / sizeof(FAT12_DirEntry);
            for (int i = 0; i < per; i++){
                if (entries[i].name[0] != 0x00 && entries[i].name[0] != 0xE5) continue;
                entries[i] = *e;
                return cache_write(lba + s, sector_buf);
            }
            cluster = fat12_next_cluster(cluster);
        }
    }
    return DON_FAT_DISK_FULL;
}

static DonResult resolve_parent(const char* path, char name83[11], int* out_cluster){
    if (*path == '/') path++;

    const char* p = path;
    FAT12_DirEntry cur;
    int in_root = 1;
    uint16_t cur_cluster = 0;

    while (1){
        // extract component
        int len = 0;
        while (p[len] && p[len] != '/') len++;
        if (len == 0 || len > 12) return DON_FAT_BAD_PATH;

        char component[13];
        memcpy(component, p, len);
        component[len] = '\0';
        p += len;

        if (*p == '\0'){
            // this is the last component: the name the create
            fat12_make83(component, name83);
            *out_cluster = in_root ? -2 : (int)cur_cluster;
            return DON_OK;
        }

        // not last, walk into it
        p++; // skip '/'
        char n83[11];
        fat12_make83(component, n83);

        DonResult err;
        if (in_root){
            if ((err = find_in_root(n83, &cur)) != 0) return err;
            in_root = 0;
        } else{
            if ((err = find_in_dir(cur_cluster, n83, &cur) != 0)) return err;
        }

        if(!(cur.attr & 0x10)) return DON_FAT_NOT_A_DIR; // not a directory
        cur_cluster = cur.start_cluster;
    }
}

static DonResult make_entry(const char* path, uint8_t attr){
    char name83[11];
    int parent;
    DonResult r = resolve_parent(path, name83, &parent);
    if (r != DON_OK) return r;

    if (parent == -1) return DON_FAT_BAD_PATH;

    uint16_t cluster = fat12_alloc_cluster();
    if (cluster == 0) return DON_FAT_DISK_FULL;

    // zero the cluster
    uint8_t zero[512];
    memset(zero, 0, 512);
    for(uint8_t s = 0; s < sectors_per_cluster; s++){
        DonResult r = cache_write(cluster_to_lba(cluster) + s, zero);
        if (r != DON_OK) return r;
    }
    
    // build dir entry
    FAT12_DirEntry e;
    memset(&e, 0, sizeof(e));
    memcpy(e.name, name83, 8);
    memcpy(e.ext, name83 + 8, 3);
    e.attr = attr;
    e.start_cluster = cluster;
    e.size = 0;

    // if directory, write . and .. into it
    if (attr & 0x10){
        uint8_t dir_buf[512];
        memset(dir_buf, 0, 512);
        FAT12_DirEntry* dot = (FAT12_DirEntry*)dir_buf;
        memset(dot[0].name, ' ', 8);
        dot[0].name[0] = '.';
        memset(dot[0].ext, ' ', 3);
        dot[0].attr = 0x10;
        dot[0].start_cluster = cluster;
        memset(dot[1].name, ' ', 8); dot[1].name[0] = '.'; dot[1].name[1] = '.';
        memset(dot[1].ext, ' ', 3);
        dot[1].attr = 0x10;
        dot[1].start_cluster = (parent == -2) ? 0 : (uint16_t)parent;
        cache_write(cluster_to_lba(cluster), dir_buf);
    }

    int ret = (parent == -2)
        ? write_entry_root(&e)
        : write_entry_dir((uint16_t)parent, &e);
    if(ret != 0) return ret;

    return fat12_flush_fat();
}

DonResult fat12_create_file(const char* path){return make_entry(path, 0x20);}
DonResult fat12_mkdir(const char* path){return make_entry(path, 0x10);}

DonResult fat12_flush(void){
    for(int i = 0; i < FLOPPY_SECTORS; i++){
        if (!dirty[i]) continue;
        if (floppy_write_sector(i, floppy_cache + i * 512) != 0) return DON_FAT_IO_ERROR;
        dirty[i] = 0;
    }
    return 0;
}
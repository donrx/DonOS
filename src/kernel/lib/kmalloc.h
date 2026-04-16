#pragma once
#include <stdint.h>
#include "result.h"

typedef struct {
    uint32_t addr;
    uint32_t size;
    uint8_t used;
} HeapBlockInfo;

void heap_init(uint32_t start_addr, uint32_t size_bytes);
void* kmalloc(uint32_t size);
void kfree(void* ptr);
void heap_dump(HeapBlockInfo* buf, uint32_t* count);
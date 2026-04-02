#pragma once
#include <stdint.h>

void heap_init(uint32_t start_addr, uint32_t size_bytes);
void* kmalloc(uint32_t size);
void kfree(void* ptr);
void heap_dump();
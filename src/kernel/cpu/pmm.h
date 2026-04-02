#pragma once
#include <stdint.h>
#include "memory_map.h"

#define PAGE_SIZE 4096
#define MAX_FRAMES 32768 // 128MB RAM

void pmm_init(e820_entry_t* map, uint32_t count);
void pmm_mark_used(uint32_t frame); // mark a frame used
void pmm_mark_free(uint32_t frame); // mark a frame free
int32_t pmm_alloc(); // returns frame number, or -1 if out of memory
void pmm_free(uint32_t frame); // free a frame

uint32_t pmm_frames_free(); // get free frames count
uint32_t pmm_frames_used(); // get used frames count
int pmm_frame_used(uint32_t frame);
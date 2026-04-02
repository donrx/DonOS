#pragma once
#include <stdint.h>

extern uint32_t page_dir[1024];
extern uint32_t page_table[1024];

void paging_init();
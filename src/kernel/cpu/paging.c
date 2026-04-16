#include"paging.h"
#include<stdint.h>

// 4kb aligned
__attribute__((aligned(4096))) uint32_t page_dir[1024];
__attribute__((aligned(4096))) uint32_t page_table[1024];
__attribute__((aligned(4096))) uint32_t page_table2[1024];
__attribute__((aligned(4096))) uint32_t page_table3[1024];

void paging_init(){
    // clear the tabe directory (mask all entries with not present)
    for(int i = 0; i < 1024; i++){
        page_dir[i] = 0x000000002; // not present, read/write
    }

    // identity map first 4MB
    for (int i = 0; i < 1024; i++){
        page_table[i] = (i * 0x1000) | 0x03; // address | present | writable
    }
    for (int i = 0; i < 1024; i++){
        page_table2[i] = ((i + 1024) * 0x1000) | 0x03; // address | present | writable
    }
    for (int i = 0; i < 1024; i++){
        page_table3[i] = ((i + 2048) * 0x1000) | 0x03; // address | present | writable
    }

    // point page_dir[0] at our page table (present, writable)
    page_dir[0] = (uint32_t)page_table | 0x03;
    page_dir[1] = (uint32_t)page_table2 | 0x03;
    page_dir[2] = (uint32_t)page_table3 | 0x03;

    // load CR3
    __asm__ volatile ("mov %0, %%cr3" : : "r"(page_dir));

    // enable paging by setting bit 31 of CR0
    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0));
}
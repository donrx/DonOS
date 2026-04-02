#include "kmalloc.h"
#include "kprintf.h"

// every block start with this header
typedef struct Block {
    uint32_t size;
    uint8_t used;
    struct Block* next; // next block of chain
    struct Block* prev; // previous block of chain
} Block;

#define HEADER_SIZE sizeof(Block)
#define MIN_SPLIT (HEADER_SIZE + 8)

struct Block* heap_start = 0;

void heap_init(uint32_t start_addr, uint32_t size_bytes){
    heap_start = (Block*)start_addr;
    heap_start->size = size_bytes - HEADER_SIZE;
    heap_start->used = 0;
    heap_start->next = 0;
    heap_start->prev = 0;
}

void* kmalloc(uint32_t size){
    // align to 4 bytes
    size = (size + 3) & ~3;
    Block* b = heap_start;
    while(b){
        if (!b->used && b->size >= size){
            // split if there's enough room for a new block after this
            if (b->size >= size + MIN_SPLIT){
                Block* rest = (Block*)((uint8_t*)b + HEADER_SIZE + size);
                rest->size = b->size - size - HEADER_SIZE;
                rest->used = 0;
                rest->next = b->next;
                rest->prev = b;
                if (b->next) b->next->prev = rest;
                b->next = rest;
                b->size = size;
            }
            b->used = 1;
            return (void*)((uint8_t*)b + HEADER_SIZE);
        }
        b = b->next;
    }
    kprintf("\nkmalloc: out of heap memory!");
    return 0;
}

void kfree(void* ptr){
    if(!ptr) return;

    Block* b = (Block*)((uint8_t*)ptr - HEADER_SIZE);
    b->used = 0;

    // merge with next if free
    while(b->next && !b->next->used){
        b->size += HEADER_SIZE + b->next->size;
        if (b->next->next) b->next->next->prev = b;
        b->next = b->next->next;
    }

    // merge with prev if free
    while(b->prev && !b->prev->used){
        Block* p = b->prev;
        p->size += HEADER_SIZE + b->size;
        p->next = b->next;
        if (b->next) b->next->prev = p;
        b = p;
    }
}

void heap_dump(){
    Block* b = heap_start;
    int i = 0;
    while (b){
        kprintf("\n[%d] addr=0x%x size=%d %s\n",
            i++,
            (uint32_t)b + HEADER_SIZE,
            b->size,
            b->used ? "USED" : "free"
        );
        b = b->next;
    }
}
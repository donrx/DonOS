#include "pmm.h"

extern uint8_t _kernel_start;
extern uint8_t _kernel_end;

#define BITMAP_SIZE (MAX_FRAMES / 32)

static uint32_t bitmap[BITMAP_SIZE];
static uint32_t total_frames;
static uint32_t used_frames;

static void set_bit(uint32_t frame){
    bitmap[frame / 32] |= (1 << (frame % 32));
}

static void clear_bit(uint32_t frame){
    bitmap[frame / 32] &= ~(1 << (frame % 32));
}

static int test_bit(uint32_t frame){
    return bitmap[frame / 32] & (1 << (frame % 32));
}

void pmm_init(e820_entry_t* map, uint32_t count){
    for (int i = 0; i < BITMAP_SIZE; i++) bitmap[i] = 0xFFFFFFFF;
    used_frames = MAX_FRAMES;
    total_frames = MAX_FRAMES;

    // free usable regions
    for(uint32_t i = 0; i < count; i++){
        if(map[i].type != 1) continue;
        uint32_t fs = (uint32_t)(map[i].addr / PAGE_SIZE);
        uint32_t fe = (uint32_t)((map[i].addr + map[i].len) / PAGE_SIZE);
        if (fe > MAX_FRAMES) fe = MAX_FRAMES;
        for (uint32_t f = fs; f < fe; f++){
            if (test_bit(f)){
                clear_bit(f); used_frames--;
            }
        }
        if(fe > total_frames) total_frames = fe;
    }

    for(uint32_t f = 0; f < 256; f++) pmm_mark_used(f); // low 1MB (kernel)

    uint32_t ks = (uint32_t)&_kernel_start / PAGE_SIZE;
    uint32_t ke = ((uint32_t)&_kernel_end + PAGE_SIZE - 1) / PAGE_SIZE;
    for(uint32_t f = ks; f < ke; f++){
        pmm_mark_used(f);
    }

    uint32_t bs = (uint32_t)bitmap / PAGE_SIZE;
    uint32_t be = ((uint32_t)bitmap + sizeof(bitmap) + PAGE_SIZE - 1) / PAGE_SIZE;
    for(uint32_t f = bs; f < be; f++){
        pmm_mark_used(f); // bitmap itself
    }
}

void pmm_mark_used(uint32_t frame){
    if(!test_bit(frame)){
        set_bit(frame);
        used_frames++;
    }
}

void pmm_mark_free(uint32_t frame){
    if(test_bit(frame)){
        clear_bit(frame);
        used_frames--;
    }
}

DonResult pmm_alloc(uint32_t *frame){
    for(uint32_t i = 0; i < BITMAP_SIZE; i++){
        if(bitmap[i] == 0xFFFFFFFF) continue; // all 32 used, skip

        // check each bit to see which one is 0
        for (int bit = 0; bit < 32; bit++){
            uint32_t frame_idx = i * 32 + bit;
            if(frame_idx >= total_frames) return DON_OOM;
            if(!test_bit(frame_idx)){ // if its 0, allocate the frame
                set_bit(frame_idx);
                used_frames++;
                *frame = frame_idx;
                return DON_OK;
            }
        }
    }
    return DON_OOM; // out of frame
}

void pmm_free(uint32_t frame){
    pmm_mark_free(frame);
}

uint32_t pmm_frames_free() {return total_frames - used_frames; }
uint32_t pmm_frames_used() {return used_frames; }
int pmm_frame_used(uint32_t frame) { return test_bit(frame);}
#include "pit.h"
#include "lib/io.h"

#define PIT_BASE_HZ 1193182
#define PIT_CMD 0x43
#define PIT_CHANNEL0 0x40

volatile uint32_t pit_ticks = 0;

void pit_init(uint32_t hz){
    uint32_t divisor = PIT_BASE_HZ / hz;
    outb(PIT_CMD, 0x36);
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)(divisor >> 8));
}

void pit_tick(){
    pit_ticks++;
}

void pit_sleep(uint32_t ms){
    uint32_t ticks_to_wait = ms / 10;
    uint32_t start_ticks = pit_ticks;

    while (pit_ticks < start_ticks + ticks_to_wait){
        asm volatile("hlt");
    }
}
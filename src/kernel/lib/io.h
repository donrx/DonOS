#pragma once
#include <stdint.h>

// I/O helpers

// Out byte
static inline void outb(uint16_t port, uint8_t val){
    // in assembly:
    /*
        mov al, val
        mov dx, port
        outb al, dx
    */
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

// In byte
static inline uint8_t inb(uint16_t port){
    // in assembly:
    /*
        mov dx, port
        inb al, dx
        mov val, al
    */
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static inline void io_wait() {
    outb(0x80, 0); // write garbage to unused port to wait 1 microsecond for the previous command to arrive
}
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t gs, fs, es, ds; // segments
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax; // general purpose registers
    uint32_t int_no, error_code; // interrupt and error
    uint32_t eip, cs, elflags, useresp, ss; // something
} __attribute__((packed)) Registers;

void isr_handler(Registers* r);
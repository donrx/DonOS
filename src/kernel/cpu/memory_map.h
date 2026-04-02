#pragma once
#include <stdint.h>

// includes the memory map type

typedef struct{
    uint64_t addr;
    uint64_t len;
    uint32_t type;
    uint32_t acpi;
} __attribute__((packed)) e820_entry_t;
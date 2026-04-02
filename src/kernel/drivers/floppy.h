#pragma once
#include <stdint.h>

extern volatile uint8_t floppy_irq_fired; // setup by isr_handler on IRQ6

void floppy_init(void);
int floppy_read_sector(uint32_t lba, uint8_t* buf); //0 = ok, -1 = err
int floppy_write_sector(uint32_t lba, uint8_t* buf);
void floppy_motor_on(void);
void floppy_motor_off(void);
int floppy_cache_disk(uint8_t* cache);
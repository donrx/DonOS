#pragma once
#include <stdint.h>
#include "result.h"

extern volatile uint8_t floppy_irq_fired; // setup by isr_handler on IRQ6

DonResult floppy_init(void);
DonResult floppy_read_sector(uint32_t lba, uint8_t* buf); //0 = ok, -1 = err
DonResult floppy_write_sector(uint32_t lba, uint8_t* buf);
DonResult floppy_read_track(uint8_t track, uint8_t head);
DonResult floppy_write_track(uint8_t track, uint8_t head, uint8_t* src);
DonResult floppy_motor_on(void);
DonResult floppy_motor_off(void);
DonResult floppy_cache_disk(uint8_t* cache);